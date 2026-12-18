// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#include <xs1.h>
#include <platform.h>
#include <string.h>

#include "wifi.h"
#include "wf200_host.h"
#include "xassert.h"

#define DEBUG_UNIT LIB_WIFI
#include "debug_print.h"

/* Frames are also read from the WF200 at this interval, in case an
 * interrupt is missed. */
#define WIFI_POLL_PERIOD_TICKS  (XS1_TIMER_HZ / 20)

/* Buffer for a frame passing between an interface and the host layer */
static uint8_t frame_buf[ETHERNET_MAX_PACKET_SIZE];

void wifi_wf200(server ethernet_cfg_if i_cfg[n_cfg], static const unsigned n_cfg,
                server ethernet_rx_if i_rx,
                server ethernet_tx_if i_tx[n_tx], static const unsigned n_tx,
                server wifi_ctrl_if i_ctrl[n_ctrl], static const unsigned n_ctrl,
                wifi_wf200_ports_t &ports,
                fl_QSPIPorts &flash_ports)
{
  // Events queued for each control client
  uint8_t event_queue[WIFI_MAX_CTRL_CLIENTS][WIFI_EVENT_QUEUE_LEN];
  unsigned event_head[WIFI_MAX_CTRL_CLIENTS];
  unsigned event_count[WIFI_MAX_CTRL_CLIENTS];
  int event_notified[WIFI_MAX_CTRL_CLIENTS];
  int rx_notified = 0;
  timer tmr;
  unsigned poll_time;

  xassert(n_ctrl <= WIFI_MAX_CTRL_CLIENTS && msg("Too many wifi_ctrl_if clients: increase WIFI_MAX_CTRL_CLIENTS"));

  for (unsigned c = 0; c < WIFI_MAX_CTRL_CLIENTS; c++) {
    event_head[c] = 0;
    event_count[c] = 0;
    event_notified[c] = 0;
  }

  (void)wf200_host_start(ports, flash_ports);

  tmr :> poll_time;
  poll_time += WIFI_POLL_PERIOD_TICKS;

  while (1) {
    // Pass events from the host layer to every control client
    unsigned event;
    while ((event = wf200_host_event_pop()) != WIFI_EVENT_NONE) {
      for (unsigned c = 0; c < n_ctrl; c++) {
        if (event_count[c] == WIFI_EVENT_QUEUE_LEN) {
          // Drop the oldest event
          event_head[c] = (event_head[c] + 1) % WIFI_EVENT_QUEUE_LEN;
          event_count[c]--;
        }
        event_queue[c][(event_head[c] + event_count[c]) % WIFI_EVENT_QUEUE_LEN] = (uint8_t)event;
        event_count[c]++;
      }
    }
    for (unsigned c = 0; c < n_ctrl; c++) {
      if (event_count[c] > 0 && !event_notified[c]) {
        i_ctrl[c].event_ready();
        event_notified[c] = 1;
      }
    }
    if (wf200_host_rx_count() > 0 && !rx_notified) {
      i_rx.packet_ready();
      rx_notified = 1;
    }

    select {
      case wf200_host_irq_enabled() => ports.p_wirq when pinseq(1) :> void:
        wf200_host_poll();
        break;

      case tmr when timerafter(poll_time) :> void:
        wf200_host_poll();
        poll_time += WIFI_POLL_PERIOD_TICKS;
        break;

      // ethernet_rx_if
      case i_rx.get_index() -> size_t index:
        index = 0;
        break;

      case i_rx.get_packet(ethernet_packet_info_t &desc, char data[n], unsigned n):
        unsigned type = ETH_NO_DATA;
        int len = wf200_host_rx_pop(frame_buf, sizeof(frame_buf), type);
        rx_notified = 0;
        desc.timestamp = 0;
        desc.src_ifnum = 0;
        desc.filter_data = 0;
        if (len < 0) {
          desc.type = ETH_NO_DATA;
          desc.len = 0;
        } else {
          if (len > n) {
            len = n;
          }
          memcpy(data, frame_buf, len);
          desc.type = (eth_packet_type_t)type;
          desc.len = len;
        }
        break;

      // ethernet_tx_if
      case i_tx[int i]._init_send_packet(size_t n, size_t ifnum):
        break;

      case i_tx[int i]._complete_send_packet(char packet[n], unsigned n,
                                             int request_timestamp, size_t ifnum):
        if (n <= sizeof(frame_buf)) {
          memcpy(frame_buf, packet, n);
          (void)wf200_host_tx(frame_buf, n);
        }
        break;

      case i_tx[int i]._get_outgoing_timestamp() -> unsigned timestamp:
        timestamp = 0;
        break;

      // ethernet_cfg_if
      case i_cfg[int i].set_macaddr(size_t ifnum, const uint8_t mac_address[MACADDR_NUM_BYTES]):
        uint8_t mac[MACADDR_NUM_BYTES];
        memcpy(mac, mac_address, MACADDR_NUM_BYTES);
        wf200_host_set_mac(mac);
        break;

      case i_cfg[int i].get_macaddr(size_t ifnum, uint8_t mac_address[MACADDR_NUM_BYTES]):
        uint8_t mac[MACADDR_NUM_BYTES];
        wf200_host_get_mac(mac);
        memcpy(mac_address, mac, MACADDR_NUM_BYTES);
        break;

      case i_cfg[int i].set_link_state(int ifnum, ethernet_link_state_t new_state, ethernet_speed_t speed):
        // The link state follows the WiFi connection
        break;

#if ENABLE_MAC_START_NOTIFICATION
      case i_cfg[int i].ack_mac_start():
        break;
#endif

      case i_cfg[int i].get_link_state(int ifnum, unsigned &link_state, unsigned &link_speed):
        link_state = wf200_host_link_up() ? ETHERNET_LINK_UP : ETHERNET_LINK_DOWN;
        link_speed = LINK_100_MBPS_FULL_DUPLEX;
        break;

      // The WF200 filters frames by MAC address itself, so filters are accepted
      // and not applied.
      case i_cfg[int i].add_macaddr_filter(size_t client_num, int is_hp,
                                           ethernet_macaddr_filter_t entry) ->
                                           ethernet_macaddr_filter_result_t result:
        result = ETHERNET_MACADDR_FILTER_SUCCESS;
        break;

      case i_cfg[int i].del_macaddr_filter(size_t client_num, int is_hp,
                                           ethernet_macaddr_filter_t entry):
        break;

      case i_cfg[int i].del_all_macaddr_filters(size_t client_num, int is_hp):
        break;

      case i_cfg[int i].add_ethertype_filter(size_t client_num, uint16_t ethertype):
        break;

      case i_cfg[int i].del_ethertype_filter(size_t client_num, uint16_t ethertype):
        break;

      case i_cfg[int i].get_tile_id_and_timer_value(unsigned &tile_id, unsigned &time_on_tile):
        tile_id = get_local_tile_id();
        tmr :> time_on_tile;
        break;

      case i_cfg[int i].set_egress_qav_idle_slope(size_t ifnum, unsigned slope):
        break;

      case i_cfg[int i].set_egress_qav_idle_slope_bps(size_t ifnum, unsigned bits_per_second):
        break;

      case i_cfg[int i].set_egress_qav_credit_limit(size_t ifnum, int payload_limit_bytes):
        break;

      case i_cfg[int i].set_ingress_timestamp_latency(size_t ifnum, ethernet_speed_t speed, unsigned value):
        break;

      case i_cfg[int i].set_egress_timestamp_latency(size_t ifnum, ethernet_speed_t speed, unsigned value):
        break;

      case i_cfg[int i].enable_strip_vlan_tag(size_t client_num):
        break;

      case i_cfg[int i].disable_strip_vlan_tag(size_t client_num):
        break;

      case i_cfg[int i].enable_link_status_notification(size_t client_num):
        break;

      case i_cfg[int i].disable_link_status_notification(size_t client_num):
        break;

      case i_cfg[int i].exit(void):
        break;

      // wifi_ctrl_if
      case i_ctrl[int i].get_event() -> wifi_event_t result:
        result = WIFI_EVENT_NONE;
        if (event_count[i] > 0) {
          result = (wifi_event_t)event_queue[i][event_head[i]];
          event_head[i] = (event_head[i] + 1) % WIFI_EVENT_QUEUE_LEN;
          event_count[i]--;
        }
        event_notified[i] = 0;
        break;

      case i_ctrl[int i].scan() -> wifi_result_t result:
        result = (wifi_result_t)wf200_host_scan();
        break;

      case i_ctrl[int i].get_num_scan_results() -> unsigned num_results:
        num_results = wf200_host_num_scan_results();
        break;

      case i_ctrl[int i].get_scan_result(unsigned index, wifi_scan_result_t &scan_result) -> wifi_result_t result:
        wifi_scan_result_t tmp;
        result = (wifi_result_t)wf200_host_get_scan_result(index, tmp);
        if (result == WIFI_SUCCESS) {
          scan_result = tmp;
        }
        break;

      case i_ctrl[int i].connect(const char ssid[ssid_len], unsigned ssid_len,
                                 const char key[key_len], unsigned key_len,
                                 wifi_security_t security) -> wifi_result_t result:
        char ssid_copy[WIFI_SSID_MAX_LEN];
        char key_copy[WIFI_KEY_MAX_LEN];
        if (ssid_len == 0 || ssid_len > WIFI_SSID_MAX_LEN || key_len > WIFI_KEY_MAX_LEN) {
          result = WIFI_ERROR_INVALID;
        } else {
          memcpy(ssid_copy, ssid, ssid_len);
          if (key_len > 0) {
            memcpy(key_copy, key, key_len);
          }
          result = (wifi_result_t)wf200_host_connect(ssid_copy, ssid_len, key_copy, key_len, security);
          // Do not leave the passphrase on the stack
          memset(key_copy, 0, sizeof(key_copy));
        }
        break;

      case i_ctrl[int i].disconnect() -> wifi_result_t result:
        result = (wifi_result_t)wf200_host_disconnect();
        break;

      case i_ctrl[int i].get_status(wifi_status_t &status):
        wifi_status_t tmp;
        wf200_host_get_status(tmp);
        status = tmp;
        break;

      case i_ctrl[int i].set_antenna(wifi_antenna_t antenna) -> wifi_result_t result:
        result = (wifi_result_t)wf200_host_set_antenna(antenna);
        break;
    }
  }
}
