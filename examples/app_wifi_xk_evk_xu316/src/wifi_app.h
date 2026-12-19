// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef WIFI_APP_H_
#define WIFI_APP_H_

#include "wifi.h"

/** Scan, connect to the network in wifi_credentials.h, reconnect if the
 *  connection is lost, and report the signal strength. */
void wifi_app(client wifi_ctrl_if i_wifi);

#endif // WIFI_APP_H_
