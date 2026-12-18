// Copyright 2015-2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef WIFI_H_
#define WIFI_H_

/**
 * \file wifi.h
 * \brief WiFi station driver for the Silicon Labs WF200 (WFM200S module).
 *
 * The driver task, wifi_wf200(), serves the lib_ethernet MAC interfaces
 * (ethernet_cfg_if, ethernet_rx_if, ethernet_tx_if), so a TCP/IP stack such
 * as lib_xtcp connects to it as it would to an Ethernet MAC. A further
 * interface, wifi_ctrl_if, scans for and connects to access points.
 */

#include <stdint.h>
#include <stddef.h>
#include <xccompat.h>
#include <quadflash.h>
#include "ethernet.h"

#ifdef __wifi_conf_h_exists__
#include "wifi_conf.h"
#endif

/** Maximum length of an SSID in bytes. */
#define WIFI_SSID_MAX_LEN           (32)

/** Maximum length of a passphrase in bytes. */
#define WIFI_KEY_MAX_LEN            (64)

#ifndef WIFI_MAX_SCAN_RESULTS
/** Number of access points kept from a scan. The strongest are kept. */
#define WIFI_MAX_SCAN_RESULTS       (16)
#endif

#ifndef WIFI_MAX_CTRL_CLIENTS
/** Maximum number of wifi_ctrl_if clients which receive events. */
#define WIFI_MAX_CTRL_CLIENTS       (4)
#endif

#ifndef WIFI_EVENT_QUEUE_LEN
/** Number of events queued for each wifi_ctrl_if client. */
#define WIFI_EVENT_QUEUE_LEN        (8)
#endif

#ifndef WIFI_RX_QUEUE_LEN
/** Number of received frames queued for the ethernet_rx_if client. */
#define WIFI_RX_QUEUE_LEN           (8)
#endif

#ifndef WIFI_ANTENNA
/** Antenna used after the WF200 starts. See wifi_antenna_t. The default is
 *  the antenna on the XK-EVK-XU316 PCB, which is on RF port 1. */
#define WIFI_ANTENNA                WIFI_ANTENNA_1
#endif

#ifndef WIFI_WF200_SPI_CLOCK_DIVISOR
/** SPI clock divisor applied to the 100 MHz reference clock. SCLK is
 *  100 / (4 * divisor) MHz, or 50 MHz when the divisor is 0. */
#define WIFI_WF200_SPI_CLOCK_DIVISOR (1)
#endif

#ifndef WIFI_WF200_SPI_SAMPLE_DELAY
/** MISO sample delay, a value of spi_master_sample_delay_t from lib_spi. */
#define WIFI_WF200_SPI_SAMPLE_DELAY (0)
#endif

#ifndef WIFI_WF200_FW_OFFSET
/** Offset in bytes of the WF200 firmware image within the flash data
 *  partition. */
#define WIFI_WF200_FW_OFFSET        (0)
#endif

/** Magic number at the start of the WF200 firmware image in flash: the bytes
 *  'W', 'F', 'X', '0' read as a little-endian word. The magic is followed by
 *  the firmware length as a little-endian word, then the firmware itself. */
#define WIFI_WF200_FW_MAGIC         (0x30584657)

/** Result of a WiFi control request. */
typedef enum wifi_result_t {
  WIFI_SUCCESS = 0,     /**< The request was accepted. */
  WIFI_ERROR,           /**< The WF200 rejected the request or did not respond. */
  WIFI_ERROR_NOT_READY, /**< The WF200 has not started. */
  WIFI_ERROR_BUSY,      /**< Another request of the same kind is in progress. */
  WIFI_ERROR_INVALID    /**< A parameter is not valid. */
} wifi_result_t;

/** Security mode for connecting to an access point. */
typedef enum wifi_security_t {
  WIFI_SECURITY_AUTO = 0,   /**< Choose from the last scan result for the SSID.
                                 WPA2 is used if the SSID was not found and
                                 a key is given, otherwise open. */
  WIFI_SECURITY_OPEN,       /**< No security. */
  WIFI_SECURITY_WEP,        /**< WEP. */
  WIFI_SECURITY_WPA_WPA2,   /**< WPA or WPA2 personal. */
  WIFI_SECURITY_WPA2,       /**< WPA2 personal only. */
  WIFI_SECURITY_WPA3,       /**< WPA3 personal (SAE) only. */
  WIFI_SECURITY_WPA2_WPA3   /**< WPA3 transition mode: WPA3 or WPA2. */
} wifi_security_t;

/** Antenna configuration. The values match sl_wfx_antenna_config_t. */
typedef enum wifi_antenna_t {
  WIFI_ANTENNA_1 = 0,       /**< RF port 1 only. On XK-EVK-XU316 this is the PCB antenna. */
  WIFI_ANTENNA_2,           /**< RF port 2 only. On XK-EVK-XU316 this is the U.FL connector J17. */
  WIFI_ANTENNA_TX1_RX2,     /**< Transmit on RF port 1, receive on RF port 2. */
  WIFI_ANTENNA_TX2_RX1,     /**< Transmit on RF port 2, receive on RF port 1. */
  WIFI_ANTENNA_DIVERSITY    /**< The WF200 chooses between the RF ports. */
} wifi_antenna_t;

/** State of the WiFi station. */
typedef enum wifi_state_t {
  WIFI_STATE_STARTING = 0,  /**< The WF200 firmware is loading. */
  WIFI_STATE_FAILED,        /**< The WF200 failed to start. */
  WIFI_STATE_IDLE,          /**< Started and not connected. */
  WIFI_STATE_CONNECTING,    /**< A connection is in progress. */
  WIFI_STATE_CONNECTED      /**< Connected to an access point. */
} wifi_state_t;

/** Event reported to wifi_ctrl_if clients. */
typedef enum wifi_event_t {
  WIFI_EVENT_NONE = 0,      /**< No event. */
  WIFI_EVENT_READY,         /**< The WF200 has started (or restarted after an error). */
  WIFI_EVENT_START_FAILED,  /**< The WF200 failed to start. */
  WIFI_EVENT_SCAN_COMPLETE, /**< A scan has finished. Read the results with get_scan_result(). */
  WIFI_EVENT_CONNECTED,     /**< Connected to an access point. The link is up. */
  WIFI_EVENT_CONNECT_FAILED,/**< A connection attempt failed. */
  WIFI_EVENT_DISCONNECTED,  /**< Disconnected from the access point. The link is down. */
  WIFI_EVENT_ERROR          /**< The WF200 reported an error and is being restarted. */
} wifi_event_t;

/** Security flags of a scan result. The values match
 *  sl_wfx_security_mode_bitmask_t. */
#define WIFI_SECURITY_FLAG_WEP  (1 << 0)
#define WIFI_SECURITY_FLAG_WPA  (1 << 1)
#define WIFI_SECURITY_FLAG_WPA2 (1 << 2)
#define WIFI_SECURITY_FLAG_WPA3 (1 << 3)
#define WIFI_SECURITY_FLAG_PMF  (1 << 4)
#define WIFI_SECURITY_FLAG_H2E  (1 << 5)
#define WIFI_SECURITY_FLAG_PSK  (1 << 6)
#define WIFI_SECURITY_FLAG_EAP  (1 << 7)

/** An access point found by a scan. */
typedef struct wifi_scan_result_t {
  char     ssid[WIFI_SSID_MAX_LEN + 1]; /**< SSID, NUL terminated. */
  uint8_t  ssid_len;                    /**< Length of the SSID in bytes. */
  uint8_t  bssid[MACADDR_NUM_BYTES];    /**< BSSID (MAC address) of the access point. */
  uint16_t channel;                     /**< 2.4 GHz channel number. */
  int16_t  rssi_dbm;                    /**< Received signal strength in dBm. */
  uint8_t  security_flags;              /**< WIFI_SECURITY_FLAG_ bits. */
} wifi_scan_result_t;

/** Status of the WiFi station. */
typedef struct wifi_status_t {
  wifi_state_t state;                   /**< Station state. */
  char     ssid[WIFI_SSID_MAX_LEN + 1]; /**< SSID of the access point when connected. */
  uint8_t  bssid[MACADDR_NUM_BYTES];    /**< BSSID of the access point when connected. */
  uint16_t channel;                     /**< Channel when connected. */
  int16_t  rssi_dbm;                    /**< Signal strength in dBm when connected. */
  uint8_t  mac[MACADDR_NUM_BYTES];      /**< MAC address of the station. */
  wifi_antenna_t antenna;               /**< Antenna configuration in use. */
  uint8_t  fw_major;                    /**< WF200 firmware major version. */
  uint8_t  fw_minor;                    /**< WF200 firmware minor version. */
  uint8_t  fw_build;                    /**< WF200 firmware build version. */
} wifi_status_t;

/** Ports and settings for the WF200 host interface. All ports must be on
 *  the tile which runs wifi_wf200(). */
typedef struct wifi_wf200_ports_t {
#ifdef __XC__
  port     p_sclk;    /**< 1-bit SPI clock port. */
  port     p_mosi;    /**< 1-bit SPI MOSI port. */
  port     p_miso;    /**< 1-bit SPI MISO port. */
  port     p_cs;      /**< Port with the SPI chip select (active low). */
  port     p_wup_rst; /**< Port with the WF200 wake-up and reset (active low) pins. */
  port     p_wirq;    /**< 1-bit port with the WF200 interrupt request pin. */
  clock    clk;       /**< Clock block for the SPI. */
#else
  unsigned p_sclk;
  unsigned p_mosi;
  unsigned p_miso;
  unsigned p_cs;
  unsigned p_wup_rst;
  unsigned p_wirq;
  unsigned clk;
#endif
  unsigned cs_bit;    /**< Bit of p_cs connected to the chip select. */
  unsigned wup_bit;   /**< Bit of p_wup_rst connected to the wake-up pin. */
  unsigned rst_bit;   /**< Bit of p_wup_rst connected to the reset pin. */
} wifi_wf200_ports_t;

#if defined(__XC__) || defined(__DOXYGEN__)

/** Interface to control the WiFi station.
 *
 *  Requests return straight away. Their outcome is reported by an event:
 *  the client is notified with event_ready() and reads the event with
 *  get_event().
 */
typedef interface wifi_ctrl_if {
  /** Notification that one or more events are waiting. */
  [[notification]] slave void event_ready(void);

  /** Read the next event. Clears the notification. */
  [[clears_notification]] wifi_event_t get_event(void);

  /** Start a scan of all channels. WIFI_EVENT_SCAN_COMPLETE follows. */
  wifi_result_t scan(void);

  /** Get the number of results of the last scan. */
  unsigned get_num_scan_results(void);

  /** Get a result of the last scan. Results are sorted strongest first.
   *
   *  \param index   Index of the result, from 0.
   *  \param result  The scan result.
   *  \returns       WIFI_SUCCESS, or WIFI_ERROR_INVALID if the index is out of range.
   */
  wifi_result_t get_scan_result(unsigned index, wifi_scan_result_t &result);

  /** Connect to an access point. WIFI_EVENT_CONNECTED or
   *  WIFI_EVENT_CONNECT_FAILED follows.
   *
   *  \param ssid      SSID of the access point, not NUL terminated.
   *  \param ssid_len  Length of the SSID in bytes.
   *  \param key       Passphrase, not NUL terminated. Not used for open networks.
   *  \param key_len   Length of the passphrase in bytes.
   *  \param security  Security mode.
   */
  wifi_result_t connect(const char ssid[ssid_len], unsigned ssid_len,
                        const char key[key_len], unsigned key_len,
                        wifi_security_t security);

  /** Disconnect from the access point. WIFI_EVENT_DISCONNECTED follows. */
  wifi_result_t disconnect(void);

  /** Get the status of the station. */
  void get_status(wifi_status_t &status);

  /** Select the antenna configuration. */
  wifi_result_t set_antenna(wifi_antenna_t antenna);
} wifi_ctrl_if;

/** WF200 WiFi station driver task.
 *
 *  The task loads the WF200 firmware from the flash data partition, then
 *  serves its interfaces. The ethernet_cfg_if, ethernet_rx_if and
 *  ethernet_tx_if interfaces behave like those of an Ethernet MAC: frames are
 *  Ethernet II frames, and link up/down is reported on ethernet_rx_if as an
 *  ETH_IF_STATUS packet when the station connects or disconnects.
 *
 *  The MAC address of the station is set with ethernet_cfg_if set_macaddr().
 *  Until it is set, the factory MAC address of the WF200 is used.
 *
 *  The application must link libquadflash (-lquadflash).
 *
 *  \param i_cfg        Ethernet configuration interfaces.
 *  \param n_cfg        Number of configuration interfaces.
 *  \param i_rx         Ethernet receive interface (one client).
 *  \param i_tx         Ethernet transmit interfaces.
 *  \param n_tx         Number of transmit interfaces.
 *  \param i_ctrl       WiFi control interfaces.
 *  \param n_ctrl       Number of control interfaces, at most WIFI_MAX_CTRL_CLIENTS.
 *  \param ports        WF200 host interface ports.
 *  \param flash_ports  Ports of the QSPI flash which holds the WF200 firmware.
 */
void wifi_wf200(server ethernet_cfg_if i_cfg[n_cfg], static const unsigned n_cfg,
                server ethernet_rx_if i_rx,
                server ethernet_tx_if i_tx[n_tx], static const unsigned n_tx,
                server wifi_ctrl_if i_ctrl[n_ctrl], static const unsigned n_ctrl,
                wifi_wf200_ports_t &ports,
                fl_QSPIPorts &flash_ports);

#endif // __XC__ || __DOXYGEN__

#endif // WIFI_H_
