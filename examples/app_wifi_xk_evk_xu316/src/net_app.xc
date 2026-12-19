// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#include <xs1.h>
#include <string.h>

#include "net_app.h"

#define DEBUG_UNIT APP
#include "debug_print.h"

#define RX_BUFFER_SIZE  (512)
#define NO_SOCKET       (-1)

static const xtcp_ipaddr_t any_addr = {0, 0, 0, 0};

static void print_ip(const char label[], xtcp_ipaddr_t ip)
{
  debug_printf("%s %d.%d.%d.%d\n", label, ip[0], ip[1], ip[2], ip[3]);
}

void net_app(client xtcp_if i_xtcp)
{
  const uint8_t hostname[] = NET_APP_DNS_HOST;
  xtcp_ipaddr_t dns_server = {0, 0, 0, 0};
  int32_t listen_socket = NO_SOCKET;
  int32_t echo_socket = NO_SOCKET;
  uint8_t buffer[RX_BUFFER_SIZE];

  while (1) {
    int32_t id;
    select {
      case i_xtcp.event_ready():
        const xtcp_event_type_t event = i_xtcp.get_event(id);
        switch (event) {
          case XTCP_IFUP: {
            xtcp_ipconfig_t ipconfig = i_xtcp.get_netif_ipconfig(0);
            debug_printf("Network: interface up\n");
            print_ip("Network: IP address", ipconfig.ipaddr);
            print_ip("Network: netmask   ", ipconfig.netmask);
            print_ip("Network: gateway   ", ipconfig.gateway);

            // TCP echo server
            listen_socket = i_xtcp.socket(XTCP_PROTOCOL_TCP);
            if (i_xtcp.listen(listen_socket, NET_APP_ECHO_PORT, any_addr) == XTCP_SUCCESS) {
              debug_printf("Network: TCP echo server on port %d\n", NET_APP_ECHO_PORT);
            } else {
              debug_printf("Network: listen on port %d failed\n", NET_APP_ECHO_PORT);
            }

            // Look up a host name, using the gateway as the DNS server
            memcpy(dns_server, ipconfig.gateway, sizeof(xtcp_ipaddr_t));
            xtcp_host_t host = i_xtcp.request_host_by_name(hostname, sizeof(hostname), dns_server);
            if (host.ipaddr[0] != 0) {
              print_ip("Network: " NET_APP_DNS_HOST " is", host.ipaddr);
            } else {
              debug_printf("Network: looking up %s\n", hostname);
            }
            break;
          }

          case XTCP_IFDOWN:
            debug_printf("Network: interface down\n");
            if (echo_socket != NO_SOCKET) {
              i_xtcp.close(echo_socket);
              echo_socket = NO_SOCKET;
            }
            if (listen_socket != NO_SOCKET) {
              i_xtcp.close(listen_socket);
              listen_socket = NO_SOCKET;
            }
            break;

          case XTCP_DNS_RESULT:
            // id is an xtcp_error_code_t for DNS results
            if (id == XTCP_SUCCESS) {
              xtcp_host_t host = i_xtcp.request_host_by_name(hostname, sizeof(hostname), dns_server);
              print_ip("Network: " NET_APP_DNS_HOST " is", host.ipaddr);
            } else {
              debug_printf("Network: DNS lookup of %s failed (%d)\n", hostname, id);
            }
            break;

          case XTCP_ACCEPTED:
            if (echo_socket == NO_SOCKET) {
              echo_socket = id;
              xtcp_host_t remote = i_xtcp.get_ipconfig_remote(id);
              print_ip("Network: echo connection from", remote.ipaddr);
            } else {
              i_xtcp.close(id);
            }
            break;

          case XTCP_RECV_DATA: {
            int32_t len = i_xtcp.recv(id, buffer, RX_BUFFER_SIZE);
            if (len > 0) {
              if (i_xtcp.send(id, buffer, len) < 0) {
                debug_printf("Network: echo send failed\n");
              }
            }
            break;
          }

          case XTCP_CLOSED:
            i_xtcp.close(id);
            if (id == echo_socket) {
              echo_socket = NO_SOCKET;
            }
            break;

          case XTCP_TIMED_OUT:
          case XTCP_ABORTED:
            if (id == echo_socket) {
              echo_socket = NO_SOCKET;
            }
            break;

          default:
            break;
        }
        break;
    }
  }
}
