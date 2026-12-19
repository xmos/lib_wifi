// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.

/*
 * WiFi example for the XK-EVK-XU316 (xcore.ai evaluation kit).
 *
 * Tile 0 runs the WF200 driver, which is connected to the WiFi module and
 * the QSPI flash holding its firmware. Tile 1 runs the lib_xtcp TCP/IP stack
 * and the application: wifi_app() scans and connects, and net_app() reports
 * the address from DHCP, looks up a host name and runs a TCP echo server.
 */

#include <xs1.h>
#include <platform.h>
#include <string.h>
#include <quadflash.h>

#include "wifi.h"
#include "xtcp.h"
#include "wifi_app.h"
#include "net_app.h"

wifi_wf200_ports_t wifi_ports = {
  WIFI_CLK,
  WIFI_MOSI,
  WIFI_MISO,
  WIFI_CS_N,
  WIFI_WUP_RST_N,
  WIFI_WIRQ,
  on tile[0]: XS1_CLKBLK_1,
  1, // Chip select is bit 1 of port 4F
  0, // Wake-up is bit 0 of port 4E
  1  // Reset is bit 1 of port 4E
};

fl_QSPIPorts flash_ports = {
  PORT_SQI_CS,
  PORT_SQI_SCLK,
  PORT_SQI_SIO,
  on tile[0]: XS1_CLKBLK_2
};

// All zero: use DHCP
static xtcp_ipconfig_t ipconfig = {
  {0, 0, 0, 0}, // IP address
  {0, 0, 0, 0}, // Netmask
  {0, 0, 0, 0}  // Gateway
};

/* MAC address of the station. 02:xx is a locally administered address: if
 * you run more than one board on a network, give each a different address. */
void xtcp_configure_mac(unsigned netif_id, uint8_t mac_address[MACADDR_NUM_BYTES]) {
  const uint8_t mac[MACADDR_NUM_BYTES] = {0x02, 0x00, 0x00, 0x31, 0x60, 0x01};
  (void)netif_id;
  memcpy(mac_address, mac, MACADDR_NUM_BYTES);
}

enum cfg_clients  { CFG_TO_XTCP, NUM_CFG_CLIENTS };
enum tx_clients   { TX_TO_XTCP, NUM_TX_CLIENTS };
enum ctrl_clients { CTRL_TO_WIFI_APP, NUM_CTRL_CLIENTS };
enum xtcp_clients { XTCP_TO_NET_APP, NUM_XTCP_CLIENTS };

int main(void)
{
  ethernet_cfg_if i_cfg[NUM_CFG_CLIENTS];
  ethernet_rx_if i_rx;
  ethernet_tx_if i_tx[NUM_TX_CLIENTS];
  wifi_ctrl_if i_wifi[NUM_CTRL_CLIENTS];
  xtcp_if i_xtcp[NUM_XTCP_CLIENTS];

  par {
    on tile[0]: wifi_wf200(i_cfg, NUM_CFG_CLIENTS,
                           i_rx,
                           i_tx, NUM_TX_CLIENTS,
                           i_wifi, NUM_CTRL_CLIENTS,
                           wifi_ports, flash_ports);

    on tile[1]: xtcp_lwip(i_xtcp, NUM_XTCP_CLIENTS,
                          null, // mii_if
                          i_cfg[CFG_TO_XTCP], i_rx, i_tx[TX_TO_XTCP],
                          ipconfig);

    on tile[1]: wifi_app(i_wifi[CTRL_TO_WIFI_APP]);
    on tile[1]: net_app(i_xtcp[XTCP_TO_NET_APP]);
  }
  return 0;
}
