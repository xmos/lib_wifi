// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

/*
 * Host layer for the Silicon Labs WFx FMAC driver on xcore, without an RTOS.
 *
 * Everything here runs in the single task that runs wifi_wf200(). The driver
 * blocks while it waits for a confirmation from the WF200; while it waits,
 * sl_wfx_host_wait_for_confirmation() reads frames from the WF200 so that
 * received data frames and indications are not lost.
 */

#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <xcore/port.h>
#include <xcore/hwtimer.h>
#include <quadflash.h>
#include "swlock.h"

#include "sl_wfx.h"
#include "sl_wfx_host_api.h"

#include "wifi.h"
#include "wf200_host.h"
#include "wf200_spi.h"
#include "wf200_pds_brd8023a.h"

#define DEBUG_UNIT LIB_WIFI
#include "debug_print.h"

#define TICKS_PER_MS                (100000u)

/* Size and number of the buffers lent to the driver. The largest buffer the
 * driver asks for is a received frame of up to 1514 bytes plus its message
 * header, rounded up to a multiple of 64 bytes. */
#define WF200_BUF_SIZE              (1728)
#define WF200_NUM_BUFS              (4)

/* While waiting for a confirmation, the control register is read at least
 * this often even if the interrupt line is not seen high. */
#define WF200_POLL_INTERVAL_TICKS   (100 * TICKS_PER_MS)

/* Maximum time to wait for the WF200 to accept a frame for transmission. */
#define WF200_TX_TIMEOUT_TICKS      (100 * TICKS_PER_MS)

/* Number of consecutive bus errors before the WF200 is restarted. */
#define WF200_MAX_RX_ERRORS         (3)

/* Maximum frames read in one call of receive_frames(). */
#define WF200_MAX_FRAMES_PER_POLL   (32)

#define WF200_EVENT_QUEUE_LEN       (16)

#define FW_HEADER_SIZE              (8)

#define ARRAY_COUNT(a)              (sizeof(a) / sizeof((a)[0]))

/*
 * State
 */
static sl_wfx_context_t wfx_ctx;
static wifi_wf200_ports_t hif;
static fl_QSPIPorts flash_ports_copy;
static volatile int flash_ports_set;

/* Held while the flash is connected, by the firmware load or by
 * wifi_wf200_flash_read() / wifi_wf200_flash_write_sector() in another task. */
static swlock_t flash_lock = SWLOCK_INITIAL_VALUE;
static unsigned wup_rst_val;
static int irq_enabled;

static uint8_t waited_event_id;
static uint8_t posted_event_id;
static int event_posted;

static int need_restart;
static int need_abort_connect;
static unsigned rx_error_count;

static wifi_state_t state = WIFI_STATE_STARTING;
static wifi_antenna_t antenna = WIFI_ANTENNA;
static uint8_t station_mac[MACADDR_NUM_BYTES];
static int station_mac_set;
static char conn_ssid[WIFI_SSID_MAX_LEN + 1];
static uint8_t conn_bssid[MACADDR_NUM_BYTES];
static uint16_t conn_channel;

static int scanning;
static wifi_scan_result_t scan_results[WIFI_MAX_SCAN_RESULTS];
static unsigned num_scan_results;

/* Buffers lent to the driver. Word aligned. */
static uint32_t buf_pool[WF200_NUM_BUFS][WF200_BUF_SIZE / sizeof(uint32_t)];
static uint8_t buf_in_use[WF200_NUM_BUFS];

/* Queue of received frames and link status changes for ethernet_rx_if. */
typedef struct {
  uint16_t len;
  uint8_t  type;
  uint8_t  data[ETHERNET_MAX_PACKET_SIZE];
} rx_entry_t;

static rx_entry_t rx_queue[WIFI_RX_QUEUE_LEN];
static unsigned rx_head;
static unsigned rx_count;
static unsigned rx_dropped;

static uint8_t event_queue[WF200_EVENT_QUEUE_LEN];
static unsigned event_head;
static unsigned event_count;

/* Firmware image in the flash data partition. */
static int flash_connected;
static uint32_t fw_len;
static uint32_t fw_index;
static uint8_t fw_block[DOWNLOAD_BLOCK_SIZE];

/*
 * Helpers
 */
static uint32_t now(void)
{
  return get_reference_time();
}

static void wf200_delay_ticks(uint32_t ticks)
{
  const uint32_t start = now();
  while ((uint32_t)(now() - start) < ticks) {
    // busy wait
  }
}

static void wf200_delay_ms(uint32_t ms)
{
  wf200_delay_ticks(ms * TICKS_PER_MS);
}

static void wup_rst_set(unsigned bit, int value)
{
  if (value) {
    wup_rst_val |= (1u << bit);
  } else {
    wup_rst_val &= ~(1u << bit);
  }
  port_out(hif.p_wup_rst, wup_rst_val);
}

static int wirq_high(void)
{
  return (port_peek(hif.p_wirq) & 1) != 0;
}

static void event_push(wifi_event_t event)
{
  if (event_count == WF200_EVENT_QUEUE_LEN) {
    // Drop the oldest event
    event_head = (event_head + 1) % WF200_EVENT_QUEUE_LEN;
    event_count--;
  }
  event_queue[(event_head + event_count) % WF200_EVENT_QUEUE_LEN] = (uint8_t)event;
  event_count++;
}

static rx_entry_t *rx_alloc(int is_status)
{
  if (rx_count == WIFI_RX_QUEUE_LEN) {
    if (!is_status) {
      rx_dropped++;
      return NULL;
    }
    // A link status change must not be lost: drop the oldest entry
    rx_head = (rx_head + 1) % WIFI_RX_QUEUE_LEN;
    rx_count--;
    rx_dropped++;
  }
  rx_entry_t *entry = &rx_queue[(rx_head + rx_count) % WIFI_RX_QUEUE_LEN];
  rx_count++;
  return entry;
}

static void rx_push_frame(const uint8_t *data, unsigned len)
{
  if (len == 0 || len > ETHERNET_MAX_PACKET_SIZE) {
    rx_dropped++;
    return;
  }
  rx_entry_t *entry = rx_alloc(0);
  if (entry != NULL) {
    entry->type = ETH_DATA;
    entry->len = (uint16_t)len;
    memcpy(entry->data, data, len);
  }
}

static void rx_push_link_status(ethernet_link_state_t link)
{
  rx_entry_t *entry = rx_alloc(1);
  entry->type = ETH_IF_STATUS;
  entry->len = 2;
  entry->data[0] = (uint8_t)link;
  entry->data[1] = (uint8_t)LINK_100_MBPS_FULL_DUPLEX;
}

static int16_t rcpi_to_dbm(uint32_t rcpi)
{
  return (int16_t)((int)(rcpi / 2) - 110);
}

static void print_mac(const char *label, const uint8_t mac[MACADDR_NUM_BYTES])
{
  debug_printf("%s %x:%x:%x:%x:%x:%x\n", label,
               mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

/*
 * Firmware image in flash
 */
static void flash_close(void)
{
  if (flash_connected) {
    fl_disconnect();
    flash_connected = 0;
    swlock_release(&flash_lock);
  }
}

static int flash_open(void)
{
  uint8_t header[FW_HEADER_SIZE];

  if (flash_connected) {
    return 0;
  }
  swlock_acquire(&flash_lock);
  if (fl_connect(&flash_ports_copy) != 0) {
    swlock_release(&flash_lock);
    debug_printf("WF200: cannot connect to the flash\n");
    return -1;
  }
  flash_connected = 1;

  const unsigned partition_size = fl_getDataPartitionSize();
  if (partition_size < WIFI_WF200_FW_OFFSET + FW_HEADER_SIZE ||
      fl_readData(WIFI_WF200_FW_OFFSET, FW_HEADER_SIZE, header) != 0) {
    debug_printf("WF200: no flash data partition. Write the firmware image with xflash --data\n");
    flash_close();
    return -1;
  }

  const uint32_t magic = header[0] | (header[1] << 8) | (header[2] << 16) | ((uint32_t)header[3] << 24);
  fw_len = header[4] | (header[5] << 8) | (header[6] << 16) | ((uint32_t)header[7] << 24);

  if (magic != WIFI_WF200_FW_MAGIC || fw_len == 0 ||
      fw_len > partition_size - WIFI_WF200_FW_OFFSET - FW_HEADER_SIZE) {
    debug_printf("WF200: no firmware image in the flash data partition (magic %x, length %d)\n",
                 magic, fw_len);
    flash_close();
    return -1;
  }
  return 0;
}

/*
 * Flash access for other tasks on this tile
 */
#define FLASH_PAGE_MAX              (256)

static int shared_flash_connect(void)
{
  if (!flash_ports_set) {
    return -1;
  }
  swlock_acquire(&flash_lock);
  if (fl_connect(&flash_ports_copy) != 0) {
    swlock_release(&flash_lock);
    return -1;
  }
  return 0;
}

static void shared_flash_disconnect(void)
{
  fl_disconnect();
  swlock_release(&flash_lock);
}

/* Index of the data partition sector that starts at offset, or -1. */
static int data_sector_at(unsigned offset, unsigned *sector_size)
{
  unsigned start = 0;
  const unsigned n = fl_getNumDataSectors();
  for (unsigned i = 0; i < n && start <= offset; i++) {
    const unsigned size = fl_getDataSectorSize(i);
    if (start == offset) {
      *sector_size = size;
      return (int)i;
    }
    start += size;
  }
  return -1;
}

/* Non-zero if [offset, offset + size) overlaps the firmware image, or its
 * header if there is no valid image. */
static int overlaps_firmware(unsigned offset, unsigned size)
{
  uint8_t header[FW_HEADER_SIZE];
  unsigned fw_end = WIFI_WF200_FW_OFFSET + FW_HEADER_SIZE;
  if (fl_readData(WIFI_WF200_FW_OFFSET, FW_HEADER_SIZE, header) == 0) {
    const uint32_t magic = header[0] | (header[1] << 8) | (header[2] << 16) | ((uint32_t)header[3] << 24);
    const uint32_t len = header[4] | (header[5] << 8) | (header[6] << 16) | ((uint32_t)header[7] << 24);
    if (magic == WIFI_WF200_FW_MAGIC) {
      fw_end += len;
    }
  }
  return offset < fw_end && WIFI_WF200_FW_OFFSET < offset + size;
}

int wifi_wf200_flash_read(unsigned offset, unsigned size, unsigned char dst[])
{
  if (shared_flash_connect() != 0) {
    return -1;
  }
  const unsigned partition_size = fl_getDataPartitionSize();
  int result = -1;
  if (offset <= partition_size && size <= partition_size - offset) {
    result = fl_readData(offset, size, dst);
  }
  shared_flash_disconnect();
  return result == 0 ? 0 : -1;
}

int wifi_wf200_flash_write_sector(unsigned offset, unsigned size, const unsigned char src[])
{
  if (shared_flash_connect() != 0) {
    return -1;
  }
  int result = -1;
  unsigned sector_size = 0;
  const unsigned page_size = fl_getPageSize();
  const int sector = data_sector_at(offset, &sector_size);

  if (sector < 0 || size > sector_size || page_size > FLASH_PAGE_MAX || offset % page_size != 0) {
    debug_printf("WF200: flash write refused: offset %x is not the start of a sector, or size %d\n",
                 offset, size);
  } else if (overlaps_firmware(offset, sector_size)) {
    debug_printf("WF200: flash write refused: offset %x overlaps the firmware image\n", offset);
  } else if (fl_eraseDataSector((unsigned)sector) == 0) {
    uint8_t page[FLASH_PAGE_MAX];
    result = 0;
    for (unsigned done = 0; done < size && result == 0; done += page_size) {
      const unsigned n = size - done < page_size ? size - done : page_size;
      memcpy(page, &src[done], n);
      memset(&page[n], 0xFF, page_size - n);
      result = fl_writeDataPage((offset + done) / page_size, page);
    }
  }
  shared_flash_disconnect();
  return result == 0 ? 0 : -1;
}

/*
 * Frame reception
 */
static sl_status_t receive_frames(void)
{
  uint16_t control_register = 0;
  sl_status_t result;
  unsigned frames = 0;

  do {
    result = sl_wfx_receive_frame(&control_register);
    if (result != SL_STATUS_OK) {
      break;
    }
  } while ((control_register & SL_WFX_CONT_NEXT_LEN_MASK) != 0 &&
           ++frames < WF200_MAX_FRAMES_PER_POLL);

  if (result == SL_STATUS_OK || result == SL_STATUS_WIFI_NO_PACKET_TO_RECEIVE) {
    rx_error_count = 0;
  } else if (++rx_error_count >= WF200_MAX_RX_ERRORS) {
    debug_printf("WF200: frame receive error %x, restarting\n", result);
    need_restart = 1;
  }
  return result;
}

static void scan_result_add(const sl_wfx_scan_result_ind_body_t *body)
{
  wifi_scan_result_t result;
  unsigned ssid_len = body->ssid_def.ssid_length;

  if (ssid_len > WIFI_SSID_MAX_LEN) {
    ssid_len = WIFI_SSID_MAX_LEN;
  }
  memset(&result, 0, sizeof(result));
  memcpy(result.ssid, body->ssid_def.ssid, ssid_len);
  result.ssid_len = (uint8_t)ssid_len;
  memcpy(result.bssid, body->mac, MACADDR_NUM_BYTES);
  result.channel = body->channel;
  result.rssi_dbm = rcpi_to_dbm(body->rcpi);
  memcpy(&result.security_flags, &body->security_mode, sizeof(result.security_flags));

  // Update an existing entry for the BSSID
  for (unsigned i = 0; i < num_scan_results; i++) {
    if (memcmp(scan_results[i].bssid, result.bssid, MACADDR_NUM_BYTES) == 0) {
      if (result.rssi_dbm > scan_results[i].rssi_dbm) {
        scan_results[i] = result;
      }
      return;
    }
  }

  if (num_scan_results < WIFI_MAX_SCAN_RESULTS) {
    scan_results[num_scan_results++] = result;
    return;
  }

  // Table full: replace the weakest entry if this one is stronger
  unsigned weakest = 0;
  for (unsigned i = 1; i < num_scan_results; i++) {
    if (scan_results[i].rssi_dbm < scan_results[weakest].rssi_dbm) {
      weakest = i;
    }
  }
  if (result.rssi_dbm > scan_results[weakest].rssi_dbm) {
    scan_results[weakest] = result;
  }
}

static void scan_results_sort(void)
{
  // Insertion sort, strongest first
  for (unsigned i = 1; i < num_scan_results; i++) {
    wifi_scan_result_t tmp = scan_results[i];
    unsigned j = i;
    while (j > 0 && scan_results[j - 1].rssi_dbm < tmp.rssi_dbm) {
      scan_results[j] = scan_results[j - 1];
      j--;
    }
    scan_results[j] = tmp;
  }
}

/*
 * Start and restart
 */
static void buffers_reset(void)
{
  memset(buf_in_use, 0, sizeof(buf_in_use));
}

static int start_chip(void)
{
  state = WIFI_STATE_STARTING;
  irq_enabled = 0;
  need_restart = 0;
  need_abort_connect = 0;
  rx_error_count = 0;
  scanning = 0;
  waited_event_id = 0;
  event_posted = 0;
  buffers_reset();

  debug_printf("WF200: starting\n");
  const sl_status_t result = sl_wfx_init(&wfx_ctx);
  flash_close();

  if (result != SL_STATUS_OK) {
    debug_printf("WF200: start failed, status %x\n", result);
    state = WIFI_STATE_FAILED;
    event_push(WIFI_EVENT_START_FAILED);
    return -1;
  }

  debug_printf("WF200: started, firmware %d.%d.%d\n",
               wfx_ctx.firmware_major, wfx_ctx.firmware_minor, wfx_ctx.firmware_build);

  if (station_mac_set) {
    sl_wfx_mac_address_t mac;
    memcpy(mac.octet, station_mac, MACADDR_NUM_BYTES);
    if (sl_wfx_set_mac_address(&mac, SL_WFX_STA_INTERFACE) != SL_STATUS_OK) {
      debug_printf("WF200: failed to set the MAC address\n");
    }
  } else {
    memcpy(station_mac, wfx_ctx.mac_addr_0.octet, MACADDR_NUM_BYTES);
  }
  print_mac("WF200: MAC", station_mac);

  if (sl_wfx_set_antenna_config((sl_wfx_antenna_config_t)antenna) != SL_STATUS_OK) {
    debug_printf("WF200: failed to set antenna %d\n", antenna);
  }

  state = WIFI_STATE_IDLE;
  event_push(WIFI_EVENT_READY);
  return 0;
}

static void restart_chip(void)
{
  const wifi_state_t old_state = state;

  event_push(WIFI_EVENT_ERROR);
  if (old_state == WIFI_STATE_CONNECTED) {
    rx_push_link_status(ETHERNET_LINK_DOWN);
    event_push(WIFI_EVENT_DISCONNECTED);
  } else if (old_state == WIFI_STATE_CONNECTING) {
    event_push(WIFI_EVENT_CONNECT_FAILED);
  }
  if (scanning) {
    event_push(WIFI_EVENT_SCAN_COMPLETE);
  }
  (void)start_chip();
}

/*
 * Interface with wifi_wf200.xc
 */
int wf200_host_start(wifi_wf200_ports_t *ports, fl_QSPIPorts *flash_ports)
{
  memcpy(&hif, ports, sizeof(hif));
  memcpy(&flash_ports_copy, flash_ports, sizeof(flash_ports_copy));
  asm volatile("" ::: "memory");
  flash_ports_set = 1;

  port_enable(hif.p_wup_rst);
  port_enable(hif.p_wirq);

  // Hold the WF200 in reset, wake-up low, until the driver starts it
  wup_rst_val = 0;
  port_out(hif.p_wup_rst, wup_rst_val);

  wf200_spi_init(hif.clk, hif.p_cs, hif.cs_bit, hif.p_sclk, hif.p_mosi, hif.p_miso,
                 WIFI_WF200_SPI_CLOCK_DIVISOR, WIFI_WF200_SPI_SAMPLE_DELAY);

  return start_chip();
}

int wf200_host_irq_enabled(void)
{
  return irq_enabled;
}

void wf200_host_poll(void)
{
  // WIRQ stays high while the WF200 has frames for the host
  if (state != WIFI_STATE_STARTING && state != WIFI_STATE_FAILED && wirq_high()) {
    (void)receive_frames();
  }
  if (need_abort_connect) {
    need_abort_connect = 0;
    if (state == WIFI_STATE_CONNECTING && sl_wfx_send_disconnect_command() != SL_STATUS_OK) {
      // The WF200 did not accept the disconnect: report the failure here
      state = WIFI_STATE_IDLE;
      event_push(WIFI_EVENT_CONNECT_FAILED);
    }
  }
  if (need_restart) {
    restart_chip();
  }
}

unsigned wf200_host_rx_count(void)
{
  return rx_count;
}

int wf200_host_rx_pop(uint8_t frame[], unsigned max_len, unsigned *type)
{
  if (rx_count == 0) {
    return -1;
  }
  const rx_entry_t *entry = &rx_queue[rx_head];
  unsigned len = entry->len;
  if (len > max_len) {
    len = max_len;
  }
  memcpy(frame, entry->data, len);
  *type = entry->type;
  rx_head = (rx_head + 1) % WIFI_RX_QUEUE_LEN;
  rx_count--;
  return (int)len;
}

int wf200_host_tx(const uint8_t frame[], unsigned len)
{
  sl_wfx_send_frame_req_t *request = NULL;

  if (state != WIFI_STATE_CONNECTED || len == 0 || len > ETHERNET_MAX_PACKET_SIZE) {
    return -1;
  }

  const uint32_t request_len = SL_WFX_ROUND_UP_EVEN(sizeof(sl_wfx_send_frame_req_t) + len);
  if (sl_wfx_allocate_command_buffer((sl_wfx_generic_message_t **)&request,
                                     SL_WFX_SEND_FRAME_REQ_ID,
                                     SL_WFX_TX_FRAME_BUFFER,
                                     request_len) != SL_STATUS_OK) {
    return -1;
  }
  memcpy(request->body.packet_data, frame, len);

  // If the WF200 has no free input buffer, read frames (which include the
  // confirmations of earlier frames) until it has one.
  const uint32_t start = now();
  sl_status_t result;
  while ((result = sl_wfx_send_ethernet_frame(request, len, SL_WFX_STA_INTERFACE, 0)) ==
         SL_STATUS_WOULD_OVERFLOW) {
    if ((uint32_t)(now() - start) > WF200_TX_TIMEOUT_TICKS) {
      break;
    }
    (void)receive_frames();
  }

  sl_wfx_free_command_buffer((sl_wfx_generic_message_t *)request,
                             SL_WFX_SEND_FRAME_REQ_ID, SL_WFX_TX_FRAME_BUFFER);
  return result == SL_STATUS_OK ? 0 : -1;
}

unsigned wf200_host_event_pop(void)
{
  if (event_count == 0) {
    return WIFI_EVENT_NONE;
  }
  const unsigned event = event_queue[event_head];
  event_head = (event_head + 1) % WF200_EVENT_QUEUE_LEN;
  event_count--;
  return event;
}

static int started(void)
{
  return state == WIFI_STATE_IDLE || state == WIFI_STATE_CONNECTING ||
         state == WIFI_STATE_CONNECTED;
}

unsigned wf200_host_scan(void)
{
  if (!started()) {
    return WIFI_ERROR_NOT_READY;
  }
  if (scanning) {
    return WIFI_ERROR_BUSY;
  }
  num_scan_results = 0;
  const sl_status_t result = sl_wfx_send_scan_command(WFM_SCAN_MODE_ACTIVE,
                                                      NULL, 0, NULL, 0, NULL, 0, NULL);
  if (result != SL_STATUS_OK) {
    debug_printf("WF200: scan failed, status %x\n", result);
    return WIFI_ERROR;
  }
  scanning = 1;
  return WIFI_SUCCESS;
}

unsigned wf200_host_num_scan_results(void)
{
  return scanning ? 0 : num_scan_results;
}

unsigned wf200_host_get_scan_result(unsigned index, wifi_scan_result_t *result)
{
  if (scanning || index >= num_scan_results) {
    return WIFI_ERROR_INVALID;
  }
  *result = scan_results[index];
  return WIFI_SUCCESS;
}

static sl_wfx_security_mode_t security_mode(const char ssid[], unsigned ssid_len,
                                            unsigned key_len, wifi_security_t security)
{
  switch (security) {
    case WIFI_SECURITY_OPEN:      return WFM_SECURITY_MODE_OPEN;
    case WIFI_SECURITY_WEP:       return WFM_SECURITY_MODE_WEP;
    case WIFI_SECURITY_WPA_WPA2:  return WFM_SECURITY_MODE_WPA2_WPA1_PSK;
    case WIFI_SECURITY_WPA2:      return WFM_SECURITY_MODE_WPA2_PSK;
    case WIFI_SECURITY_WPA3:      return WFM_SECURITY_MODE_WPA3_SAE;
    case WIFI_SECURITY_WPA2_WPA3: return WFM_SECURITY_MODE_WPA3_SAE_WPA2_PSK;
    case WIFI_SECURITY_AUTO:
    default:
      break;
  }

  // Automatic: use the strongest scan result for the SSID
  for (unsigned i = 0; i < num_scan_results; i++) {
    const wifi_scan_result_t *r = &scan_results[i];
    if (r->ssid_len == ssid_len && memcmp(r->ssid, ssid, ssid_len) == 0) {
      const uint8_t flags = r->security_flags;
      // WPA3 (SAE) needs the host to carry out the SAE exchange, which is
      // not yet supported, so WPA2 is used wherever the network offers it.
      if (flags & WIFI_SECURITY_FLAG_WPA2) {
        return WFM_SECURITY_MODE_WPA2_PSK;
      } else if (flags & WIFI_SECURITY_FLAG_WPA3) {
        return WFM_SECURITY_MODE_WPA3_SAE;
      } else if (flags & WIFI_SECURITY_FLAG_WPA) {
        return WFM_SECURITY_MODE_WPA2_WPA1_PSK;
      } else if (flags & WIFI_SECURITY_FLAG_WEP) {
        return WFM_SECURITY_MODE_WEP;
      }
      return WFM_SECURITY_MODE_OPEN;
    }
  }
  return key_len > 0 ? WFM_SECURITY_MODE_WPA2_PSK : WFM_SECURITY_MODE_OPEN;
}

unsigned wf200_host_connect(const char ssid[], unsigned ssid_len,
                            const char key[], unsigned key_len,
                            unsigned security)
{
  if (!started()) {
    return WIFI_ERROR_NOT_READY;
  }
  if (ssid_len == 0 || ssid_len > WIFI_SSID_MAX_LEN || key_len > WIFI_KEY_MAX_LEN ||
      security > WIFI_SECURITY_WPA2_WPA3) {
    return WIFI_ERROR_INVALID;
  }
  if (state != WIFI_STATE_IDLE) {
    return WIFI_ERROR_BUSY;
  }

  const sl_wfx_security_mode_t mode = security_mode(ssid, ssid_len, key_len,
                                                    (wifi_security_t)security);
  memset(conn_ssid, 0, sizeof(conn_ssid));
  memcpy(conn_ssid, ssid, ssid_len);
  // The passphrase is never printed
  debug_printf("WF200: connecting to \"%s\", security mode %d\n", conn_ssid, mode);

  const sl_status_t result = sl_wfx_send_join_command((const uint8_t *)ssid, ssid_len,
                                                      NULL, 0, mode, 0, 0,
                                                      (const uint8_t *)key, (uint16_t)key_len,
                                                      NULL, 0);
  if (result != SL_STATUS_OK) {
    debug_printf("WF200: connect request failed, status %x\n", result);
    return WIFI_ERROR;
  }
  state = WIFI_STATE_CONNECTING;
  return WIFI_SUCCESS;
}

unsigned wf200_host_disconnect(void)
{
  if (state != WIFI_STATE_CONNECTED && state != WIFI_STATE_CONNECTING) {
    return WIFI_ERROR_INVALID;
  }
  if (sl_wfx_send_disconnect_command() != SL_STATUS_OK) {
    return WIFI_ERROR;
  }
  return WIFI_SUCCESS;
}

unsigned wf200_host_set_antenna(unsigned new_antenna)
{
  if (new_antenna > WIFI_ANTENNA_DIVERSITY) {
    return WIFI_ERROR_INVALID;
  }
  antenna = (wifi_antenna_t)new_antenna;
  if (!started()) {
    return WIFI_SUCCESS; // Applied when the WF200 starts
  }
  if (sl_wfx_set_antenna_config((sl_wfx_antenna_config_t)antenna) != SL_STATUS_OK) {
    return WIFI_ERROR;
  }
  return WIFI_SUCCESS;
}

void wf200_host_get_status(wifi_status_t *status)
{
  memset(status, 0, sizeof(*status));
  status->state = state;
  status->antenna = antenna;
  memcpy(status->mac, station_mac, MACADDR_NUM_BYTES);
  status->fw_major = wfx_ctx.firmware_major;
  status->fw_minor = wfx_ctx.firmware_minor;
  status->fw_build = wfx_ctx.firmware_build;

  if (state == WIFI_STATE_CONNECTING || state == WIFI_STATE_CONNECTED) {
    memcpy(status->ssid, conn_ssid, sizeof(status->ssid));
  }
  if (state == WIFI_STATE_CONNECTED) {
    uint32_t rcpi = 0;
    memcpy(status->bssid, conn_bssid, MACADDR_NUM_BYTES);
    status->channel = conn_channel;
    // An RCPI of 0 means that the WF200 has not yet measured the signal
    if (sl_wfx_get_signal_strength(&rcpi) == SL_STATUS_OK && rcpi != 0) {
      status->rssi_dbm = rcpi_to_dbm(rcpi);
    }
  }
}

void wf200_host_set_mac(const uint8_t mac[MACADDR_NUM_BYTES])
{
  memcpy(station_mac, mac, MACADDR_NUM_BYTES);
  station_mac_set = 1;
  if (started()) {
    sl_wfx_mac_address_t wfx_mac;
    memcpy(wfx_mac.octet, mac, MACADDR_NUM_BYTES);
    if (sl_wfx_set_mac_address(&wfx_mac, SL_WFX_STA_INTERFACE) != SL_STATUS_OK) {
      debug_printf("WF200: failed to set the MAC address\n");
    } else {
      print_mac("WF200: MAC set to", station_mac);
    }
  }
}

void wf200_host_get_mac(uint8_t mac[MACADDR_NUM_BYTES])
{
  memcpy(mac, station_mac, MACADDR_NUM_BYTES);
}

int wf200_host_link_up(void)
{
  return state == WIFI_STATE_CONNECTED;
}

/*
 * Functions required by the WFx FMAC driver (sl_wfx_host_api.h)
 */
sl_status_t sl_wfx_host_init(void)
{
  fw_index = 0;
  return flash_open() == 0 ? SL_STATUS_OK : SL_STATUS_FAIL;
}

sl_status_t sl_wfx_host_get_firmware_data(const uint8_t **data, uint32_t data_size)
{
  if (!flash_connected || data_size > sizeof(fw_block) || fw_index + data_size > fw_len) {
    return SL_STATUS_FAIL;
  }
  if (fl_readData(WIFI_WF200_FW_OFFSET + FW_HEADER_SIZE + fw_index, data_size, fw_block) != 0) {
    return SL_STATUS_FAIL;
  }
  fw_index += data_size;
  *data = fw_block;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_get_firmware_size(uint32_t *firmware_size)
{
  if (!flash_connected && flash_open() != 0) {
    return SL_STATUS_FAIL;
  }
  *firmware_size = fw_len;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_get_pds_data(const char **pds_data, uint16_t index)
{
  if (index >= ARRAY_COUNT(pds_table_brd8023a)) {
    return SL_STATUS_FAIL;
  }
  *pds_data = pds_table_brd8023a[index];
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_get_pds_size(uint16_t *pds_size)
{
  *pds_size = (uint16_t)ARRAY_COUNT(pds_table_brd8023a);
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_deinit(void)
{
  flash_close();
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_reset_chip(void)
{
  waited_event_id = 0;
  event_posted = 0;
  wup_rst_set(hif.rst_bit, 0);
  wf200_delay_ms(10);
  wup_rst_set(hif.rst_bit, 1);
  wf200_delay_ms(10);
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_set_wake_up_pin(uint8_t pin_state)
{
  wup_rst_set(hif.wup_bit, pin_state != 0);
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_wait_for_wake_up(void)
{
  // The WF200 raises its interrupt line when it is awake. Wait up to 3 ms.
  const uint32_t start = now();
  while (!wirq_high() && (uint32_t)(now() - start) < 3 * TICKS_PER_MS) {
    // busy wait
  }
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_sleep_grant(sl_wfx_host_bus_transfer_type_t type,
                                    sl_wfx_register_address_t address,
                                    uint32_t length)
{
  (void)type;
  (void)address;
  (void)length;
  // Power save is not used: keep the WF200 awake
  return SL_STATUS_WIFI_SLEEP_NOT_GRANTED;
}

sl_status_t sl_wfx_host_hold_in_reset(void)
{
  wup_rst_set(hif.rst_bit, 0);
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_setup_waited_event(uint8_t event_id)
{
  waited_event_id = event_id;
  event_posted = 0;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_wait_for_confirmation(uint8_t confirmation_id,
                                              uint32_t timeout_ms,
                                              void **event_payload_out)
{
  const uint32_t start = now();
  uint32_t last_poll = start - WF200_POLL_INTERVAL_TICKS;

  while (1) {
    if (event_posted && posted_event_id == confirmation_id) {
      event_posted = 0;
      if (event_payload_out != NULL) {
        *event_payload_out = wfx_ctx.event_payload_buffer;
      }
      return SL_STATUS_OK;
    }

    const uint32_t t = now();
    if ((uint32_t)(t - start) >= timeout_ms * TICKS_PER_MS) {
      break;
    }
    if (wirq_high() || (uint32_t)(t - last_poll) >= WF200_POLL_INTERVAL_TICKS) {
      last_poll = t;
      (void)receive_frames();
    }
  }

  debug_printf("WF200: timeout waiting for confirmation %x\n", confirmation_id);
  return SL_STATUS_TIMEOUT;
}

sl_status_t sl_wfx_host_wait(uint32_t wait_ms)
{
  wf200_delay_ms(wait_ms);
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_post_event(sl_wfx_generic_message_t *event_payload)
{
  const uint8_t id = event_payload->header.id;

#if WIFI_WF200_TRACE
  if (id != SL_WFX_RECEIVED_IND_ID && id != SL_WFX_SEND_FRAME_CNF_ID) {
    debug_printf("WF200 trace: message %x, length %d, waiting for %x\n",
                 id, event_payload->header.length, waited_event_id);
  }
#endif

  switch (id) {
    case SL_WFX_CONNECT_IND_ID: {
      const sl_wfx_connect_ind_t *ind = (const sl_wfx_connect_ind_t *)event_payload;
      if (ind->body.status == 0) {
        memcpy(conn_bssid, ind->body.mac, MACADDR_NUM_BYTES);
        conn_channel = ind->body.channel;
        state = WIFI_STATE_CONNECTED;
        debug_printf("WF200: connected to \"%s\" on channel %d\n", conn_ssid, conn_channel);
        rx_push_link_status(ETHERNET_LINK_UP);
        event_push(WIFI_EVENT_CONNECTED);
      } else {
        debug_printf("WF200: connection failed, status %d\n", ind->body.status);
        state = WIFI_STATE_IDLE;
        event_push(WIFI_EVENT_CONNECT_FAILED);
      }
      break;
    }

    case SL_WFX_DISCONNECT_IND_ID: {
      const sl_wfx_disconnect_ind_t *ind = (const sl_wfx_disconnect_ind_t *)event_payload;
      const wifi_state_t old_state = state;
      state = WIFI_STATE_IDLE;
      debug_printf("WF200: disconnected, reason %d\n", ind->body.reason);
      if (old_state == WIFI_STATE_CONNECTED) {
        rx_push_link_status(ETHERNET_LINK_DOWN);
        event_push(WIFI_EVENT_DISCONNECTED);
      } else if (old_state == WIFI_STATE_CONNECTING) {
        event_push(WIFI_EVENT_CONNECT_FAILED);
      }
      break;
    }

    case SL_WFX_RECEIVED_IND_ID: {
      const sl_wfx_received_ind_t *ind = (const sl_wfx_received_ind_t *)event_payload;
      if (ind->body.frame_type == 0) {
        rx_push_frame(&ind->body.frame[ind->body.frame_padding], ind->body.frame_length);
      }
      break;
    }

    case SL_WFX_SCAN_RESULT_IND_ID: {
      const sl_wfx_scan_result_ind_t *ind = (const sl_wfx_scan_result_ind_t *)event_payload;
      scan_result_add(&ind->body);
      break;
    }

    case SL_WFX_SCAN_COMPLETE_IND_ID:
      scanning = 0;
      scan_results_sort();
      event_push(WIFI_EVENT_SCAN_COMPLETE);
      break;

    case SL_WFX_EXT_AUTH_IND_ID: {
      const sl_wfx_ext_auth_ind_t *ind = (const sl_wfx_ext_auth_ind_t *)event_payload;
      const unsigned type = ind->body.auth_data_type;
      if (type == WFM_EXT_AUTH_DATA_TYPE_SAE_START ||
          type == WFM_EXT_AUTH_DATA_TYPE_SAE_COMMIT ||
          type == WFM_EXT_AUTH_DATA_TYPE_SAE_CONFIRM) {
        // The WF200 asks the host to carry out the WPA3 SAE exchange
        debug_printf("WF200: WPA3 (SAE) authentication is not yet supported. "
                     "Use WPA2 or WIFI_SECURITY_AUTO.\n");
        need_abort_connect = 1;
      } else if (type == WFM_EXT_AUTH_DATA_TYPE_TRANSITION_DISABLE) {
        // Information only: the access point would prefer WPA3 next time
        debug_printf("WF200: the access point indicated WPA3 transition disable\n");
      }
      break;
    }

    case SL_WFX_EXCEPTION_IND_ID: {
      const sl_wfx_exception_ind_t *ind = (const sl_wfx_exception_ind_t *)event_payload;
      debug_printf("WF200: firmware exception, reason %d\n", ind->body.reason);
      need_restart = 1;
      break;
    }

    case SL_WFX_ERROR_IND_ID: {
      const sl_wfx_error_ind_t *ind = (const sl_wfx_error_ind_t *)event_payload;
      debug_printf("WF200: firmware error, type %d\n", ind->body.type);
      need_restart = 1;
      break;
    }

    default:
      break;
  }

  if (waited_event_id != 0 && waited_event_id == id) {
    unsigned len = event_payload->header.length;
    if (len > sizeof(wfx_ctx.event_payload_buffer)) {
      len = sizeof(wfx_ctx.event_payload_buffer);
    }
    memcpy(wfx_ctx.event_payload_buffer, event_payload, len);
    waited_event_id = 0;
    posted_event_id = id;
    event_posted = 1;
  }

  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_allocate_buffer(void **buffer,
                                        sl_wfx_buffer_type_t type,
                                        uint32_t buffer_size)
{
  (void)type;
  *buffer = NULL;
  if (buffer_size > WF200_BUF_SIZE) {
    debug_printf("WF200: buffer of %d bytes requested, maximum %d\n", buffer_size, WF200_BUF_SIZE);
    return SL_STATUS_NO_MORE_RESOURCE;
  }
  for (unsigned i = 0; i < WF200_NUM_BUFS; i++) {
    if (!buf_in_use[i]) {
      buf_in_use[i] = 1;
      *buffer = buf_pool[i];
      return SL_STATUS_OK;
    }
  }
  debug_printf("WF200: no free buffer\n");
  return SL_STATUS_NO_MORE_RESOURCE;
}

sl_status_t sl_wfx_host_free_buffer(void *buffer, sl_wfx_buffer_type_t type)
{
  (void)type;
  for (unsigned i = 0; i < WF200_NUM_BUFS; i++) {
    if (buffer == (void *)buf_pool[i]) {
      buf_in_use[i] = 0;
      return SL_STATUS_OK;
    }
  }
  return SL_STATUS_FAIL;
}

sl_status_t sl_wfx_host_transmit_frame(void *frame, uint32_t frame_len)
{
  return sl_wfx_data_write(frame, frame_len);
}

sl_status_t sl_wfx_host_lock(void)
{
  // Only one task uses the driver
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_unlock(void)
{
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_init_bus(void)
{
  // The SPI master was initialised by wf200_host_start()
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_deinit_bus(void)
{
  irq_enabled = 0;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_enable_platform_interrupt(void)
{
  irq_enabled = 1;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_disable_platform_interrupt(void)
{
  irq_enabled = 0;
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_spi_cs_assert(void)
{
  wf200_spi_cs_assert();
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_spi_cs_deassert(void)
{
  wf200_spi_cs_deassert();
  return SL_STATUS_OK;
}

sl_status_t sl_wfx_host_spi_transfer_no_cs_assert(sl_wfx_host_bus_transfer_type_t type,
                                                  uint8_t *header,
                                                  uint16_t header_length,
                                                  uint8_t *buffer,
                                                  uint16_t buffer_length)
{
  wf200_spi_transfer(header, NULL, header_length);
  if (type & SL_WFX_BUS_READ) {
    wf200_spi_transfer(NULL, buffer, buffer_length);
  } else {
    wf200_spi_transfer(buffer, NULL, buffer_length);
  }
  return SL_STATUS_OK;
}

#if SL_WFX_DEBUG_MASK
void sl_wfx_host_log(const char *string, ...)
{
  va_list args;
  va_start(args, string);
  vprintf(string, args);
  va_end(args);
}
#endif
