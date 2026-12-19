// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#include <xs1.h>
#include <string.h>

#include "wifi_app.h"
#include "wifi_credentials.h"

#define DEBUG_UNIT APP
#include "debug_print.h"

#if !defined(WIFI_SSID) || !defined(WIFI_PASSWORD)
#error "wifi_credentials.h must define WIFI_SSID and WIFI_PASSWORD"
#endif

#define RECONNECT_DELAY_TICKS   (5 * XS1_TIMER_HZ)
// Timer periods must be less than 2^31 ticks (21.4 s at 100 MHz): timerafter()
// compares times as signed 32-bit differences.
#define STATUS_PERIOD_TICKS     (20 * XS1_TIMER_HZ)
#define CONNECT_CHECK_TICKS     (5 * XS1_TIMER_HZ)
#define CONNECT_TIMEOUT_CHECKS  (6)   // Give up a connection attempt after 30 s

static void print_security(uint8_t flags)
{
  if (flags & WIFI_SECURITY_FLAG_WPA3) debug_printf(" WPA3");
  if (flags & WIFI_SECURITY_FLAG_WPA2) debug_printf(" WPA2");
  if (flags & WIFI_SECURITY_FLAG_WPA)  debug_printf(" WPA");
  if (flags & WIFI_SECURITY_FLAG_WEP)  debug_printf(" WEP");
  if (flags & WIFI_SECURITY_FLAG_EAP)  debug_printf(" Enterprise");
  if ((flags & (WIFI_SECURITY_FLAG_WPA3 | WIFI_SECURITY_FLAG_WPA2 |
                WIFI_SECURITY_FLAG_WPA | WIFI_SECURITY_FLAG_WEP)) == 0) {
    debug_printf(" open");
  }
}

static void print_status(client wifi_ctrl_if i_wifi)
{
  wifi_status_t status;
  i_wifi.get_status(status);
  if (status.state == WIFI_STATE_CONNECTED && status.rssi_dbm == 0) {
    debug_printf("WiFi: \"%s\", channel %d, signal not yet measured, antenna %d\n",
                 status.ssid, status.channel, status.antenna);
  } else if (status.state == WIFI_STATE_CONNECTED) {
    debug_printf("WiFi: \"%s\", channel %d, %d dBm, antenna %d, AP %x:%x:%x:%x:%x:%x\n",
                 status.ssid, status.channel, status.rssi_dbm, status.antenna,
                 status.bssid[0], status.bssid[1], status.bssid[2],
                 status.bssid[3], status.bssid[4], status.bssid[5]);
  } else {
    debug_printf("WiFi: state %d, firmware %d.%d.%d, MAC %x:%x:%x:%x:%x:%x\n",
                 status.state, status.fw_major, status.fw_minor, status.fw_build,
                 status.mac[0], status.mac[1], status.mac[2],
                 status.mac[3], status.mac[4], status.mac[5]);
  }
}

static int connect(client wifi_ctrl_if i_wifi)
{
  const char ssid[] = WIFI_SSID;
  const char key[] = WIFI_PASSWORD;

  debug_printf("WiFi: connecting to \"%s\"\n", ssid);
  wifi_result_t result = i_wifi.connect(ssid, sizeof(ssid) - 1, key, sizeof(key) - 1,
                                        WIFI_SECURITY_AUTO);
  if (result != WIFI_SUCCESS) {
    debug_printf("WiFi: connect request failed (%d)\n", result);
    return 0;
  }
  return 1;
}

// Start a connection attempt. If the request is rejected, try again later.
static void start_connect(client wifi_ctrl_if i_wifi, int &connecting, unsigned &connect_checks,
                          timer tmr_connect, unsigned &connect_time,
                          timer tmr_reconnect, unsigned &reconnect_time, int &reconnect_pending)
{
  connect_checks = 0;
  tmr_connect :> connect_time;
  connecting = connect(i_wifi);
  if (!connecting) {
    debug_printf("WiFi: retrying in 5 s\n");
    tmr_reconnect :> reconnect_time;
    reconnect_time += RECONNECT_DELAY_TICKS;
    reconnect_pending = 1;
  }
}

void wifi_app(client wifi_ctrl_if i_wifi)
{
  timer tmr_status;
  timer tmr_reconnect;
  timer tmr_connect;
  unsigned connect_time;
  unsigned connect_checks = 0;
  int connecting = 0;
  unsigned status_time;
  unsigned reconnect_time;
  int reconnect_pending = 0;
  int connected = 0;

  tmr_status :> status_time;
  status_time += STATUS_PERIOD_TICKS;

  while (1) {
    select {
      case i_wifi.event_ready():
        wifi_event_t event = i_wifi.get_event();
        switch (event) {
          case WIFI_EVENT_READY:
            print_status(i_wifi);
            debug_printf("WiFi: scanning\n");
            if (i_wifi.scan() != WIFI_SUCCESS) {
              start_connect(i_wifi, connecting, connect_checks, tmr_connect, connect_time,
                            tmr_reconnect, reconnect_time, reconnect_pending);
            }
            break;

          case WIFI_EVENT_START_FAILED:
            debug_printf("WiFi: the WF200 failed to start. Has its firmware been written "
                         "to the flash data partition? See the README.\n");
            break;

          case WIFI_EVENT_SCAN_COMPLETE:
            unsigned num_results = i_wifi.get_num_scan_results();
            debug_printf("WiFi: found %d access points\n", num_results);
            for (unsigned i = 0; i < num_results; i++) {
              wifi_scan_result_t result;
              if (i_wifi.get_scan_result(i, result) == WIFI_SUCCESS) {
                debug_printf("  %d dBm  ch %d  \"%s\"", result.rssi_dbm, result.channel, result.ssid);
                print_security(result.security_flags);
                debug_printf("\n");
              }
            }
            if (!connected) {
              start_connect(i_wifi, connecting, connect_checks, tmr_connect, connect_time,
                            tmr_reconnect, reconnect_time, reconnect_pending);
            }
            break;

          case WIFI_EVENT_CONNECTED:
            connected = 1;
            connecting = 0;
            print_status(i_wifi);
            break;

          case WIFI_EVENT_CONNECT_FAILED:
          case WIFI_EVENT_DISCONNECTED:
            connected = 0;
            connecting = 0;
            debug_printf("WiFi: %s, retrying in 5 s\n",
                         event == WIFI_EVENT_DISCONNECTED ? "disconnected" : "connection failed");
            tmr_reconnect :> reconnect_time;
            reconnect_time += RECONNECT_DELAY_TICKS;
            reconnect_pending = 1;
            break;

          case WIFI_EVENT_ERROR:
            connected = 0;
            connecting = 0;
            debug_printf("WiFi: the WF200 reported an error and is restarting\n");
            break;

          default:
            break;
        }
        break;

      case reconnect_pending => tmr_reconnect when timerafter(reconnect_time) :> void:
        reconnect_pending = 0;
        start_connect(i_wifi, connecting, connect_checks, tmr_connect, connect_time,
                      tmr_reconnect, reconnect_time, reconnect_pending);
        break;

      // While connecting, report the driver state every 5 s, and give up
      // after 30 s
      case connecting => tmr_connect when timerafter(connect_time + CONNECT_CHECK_TICKS) :> connect_time:
        wifi_status_t status;
        i_wifi.get_status(status);
        connect_checks++;
        debug_printf("WiFi: still connecting after %d s, state %d\n", connect_checks * 5, status.state);
        if (connect_checks == CONNECT_TIMEOUT_CHECKS) {
          debug_printf("WiFi: connection timed out, disconnecting and retrying\n");
          connecting = 0;
          if (i_wifi.disconnect() != WIFI_SUCCESS) {
            tmr_reconnect :> reconnect_time;
            reconnect_time += RECONNECT_DELAY_TICKS;
            reconnect_pending = 1;
          }
        }
        break;

      case tmr_status when timerafter(status_time) :> void:
        if (connected) {
          print_status(i_wifi);
        }
        status_time += STATUS_PERIOD_TICKS;
        break;
    }
  }
}
