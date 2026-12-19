// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef NET_APP_H_
#define NET_APP_H_

#include "xtcp.h"

/** TCP port of the echo server. */
#define NET_APP_ECHO_PORT   (15534)

/** Host name looked up when the interface comes up. */
#define NET_APP_DNS_HOST    "api.spotify.com"

/** Report the address from DHCP, look up NET_APP_DNS_HOST and run a TCP echo
 *  server on NET_APP_ECHO_PORT. */
void net_app(client xtcp_if i_xtcp);

#endif // NET_APP_H_
