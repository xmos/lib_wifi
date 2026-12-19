// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef WF200_HOST_H_
#define WF200_HOST_H_

/*
 * Interface between the xC driver task (wifi_wf200.xc) and the C host layer
 * for the Silicon Labs WFx FMAC driver (wf200_host.c). All functions must be
 * called from the task that called wf200_host_start().
 */

#include <stdint.h>
#include <xccompat.h>
#include <quadflash.h>
#include "wifi.h"

/** Start the WF200: reset it, load its firmware and configure it.
 *  Returns 0 on success. An event (WIFI_EVENT_READY or
 *  WIFI_EVENT_START_FAILED) is queued either way. */
int wf200_host_start(REFERENCE_PARAM(wifi_wf200_ports_t, ports),
                     REFERENCE_PARAM(fl_QSPIPorts, flash_ports));

/** Returns non-zero if the WF200 interrupt is enabled. */
int wf200_host_irq_enabled(void);

/** Read all frames pending in the WF200 and handle any error recovery. */
void wf200_host_poll(void);

/** Number of entries in the receive queue. */
unsigned wf200_host_rx_count(void);

/** Remove the oldest entry from the receive queue.
 *  \param frame   Buffer for the frame data.
 *  \param max_len Size of the buffer.
 *  \param type    Set to the eth_packet_type_t of the entry.
 *  \returns       The entry length in bytes, or -1 if the queue is empty. */
int wf200_host_rx_pop(uint8_t frame[], unsigned max_len, REFERENCE_PARAM(unsigned, type));

/** Send an Ethernet frame. The frame is dropped if not connected.
 *  Returns 0 on success. */
int wf200_host_tx(const uint8_t frame[], unsigned len);

/** Remove the oldest event from the event queue.
 *  Returns WIFI_EVENT_NONE if the queue is empty. */
unsigned wf200_host_event_pop(void);

/* Control requests. These return a wifi_result_t value. */
unsigned wf200_host_scan(void);
unsigned wf200_host_num_scan_results(void);
unsigned wf200_host_get_scan_result(unsigned index, REFERENCE_PARAM(wifi_scan_result_t, result));
unsigned wf200_host_connect(const char ssid[], unsigned ssid_len,
                            const char key[], unsigned key_len,
                            unsigned security);
unsigned wf200_host_disconnect(void);
unsigned wf200_host_set_antenna(unsigned antenna);
void wf200_host_get_status(REFERENCE_PARAM(wifi_status_t, status));

/** Set the station MAC address. Applied now if the WF200 has started, and
 *  again whenever it restarts. */
void wf200_host_set_mac(const uint8_t mac[MACADDR_NUM_BYTES]);

/** Get the station MAC address. */
void wf200_host_get_mac(uint8_t mac[MACADDR_NUM_BYTES]);

/** Returns non-zero when connected to an access point. */
int wf200_host_link_up(void);

#endif // WF200_HOST_H_
