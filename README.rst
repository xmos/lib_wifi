:orphan:

######################
lib_wifi: WiFi station
######################

:vendor: XMOS
:version: 0.1.0
:scope: Experimental
:description: WiFi station library with lib_ethernet compatible interfaces
:category: Networking
:keywords: WiFi
:devices: xcore.ai

*******
Summary
*******

``lib_wifi`` connects an XCORE device to a WiFi network as a station (client).

A driver task for the WiFi device serves the same interfaces as a ``lib_ethernet`` MAC:
``ethernet_cfg_if``, ``ethernet_rx_if`` and ``ethernet_tx_if``. A TCP/IP stack such as
`lib_xtcp <https://www.xmos.com/libraries/lib_xtcp>`_ connects to it in the same way as to an
Ethernet MAC. A common control interface, ``wifi_ctrl_if``, scans for and connects to access
points, whichever WiFi device is used.

Supported WiFi devices:

* Silicon Labs WF200 / WFM200S over SPI, for example on the XK-EVK-XU316 evaluation kit

********
Features
********

* WiFi station (client)
* ``lib_ethernet`` compatible ``ethernet_cfg_if``, ``ethernet_rx_if`` and ``ethernet_tx_if``
* Link up and down reported to the TCP/IP stack as the station connects and disconnects
* Device independent control interface, ``wifi_ctrl_if``, with events for scan, connect and
  disconnect
* Scan results with SSID, BSSID, channel, signal strength and security
* Security mode chosen automatically from the scan result for the network
* Choice of antenna on devices with two RF ports
* Recovery from WiFi device errors by restarting the device

Silicon Labs WF200 driver:

* 2.4 GHz, with open, WEP, WPA and WPA2 personal security
* SPI host interface
* WF200 firmware loaded from the flash data partition, so it does not occupy RAM
* Example application for the XK-EVK-XU316 with DHCP, DNS and a TCP echo server

************
Known issues
************

* Station mode only: access point mode is not supported.
* One ``ethernet_rx_if`` client is supported.

Silicon Labs WF200 driver:

* WPA3 personal (SAE) is not supported: the WF200 firmware has always required the host to
  carry out the SAE exchange (since WPA3 support was added in firmware 3.10). Automatic security selection uses WPA2 on networks in WPA3 transition
  mode; WPA3-only networks cannot be joined.
* Power save is not used: the WF200 is kept awake.
* The Silicon Labs Secure Link (encryption of the SPI bus) is not used.
* The driver task blocks while the WF200 confirms a request, typically for less than a millisecond.
  Received frames are queued meanwhile.
* Multicast MAC address filters are not passed to the WF200, so multicast frames (for example
  mDNS) are not received.

****************
Development repo
****************

* `lib_wifi <https://www.github.com/xmos/lib_wifi>`_ (https://www.github.com/xmos/lib_wifi)

**************
Required tools
**************

* XMOS XTC Tools: 15.3.1

*********************************
Required libraries (dependencies)
*********************************

* `lib_ethernet <https://www.xmos.com/libraries/lib_ethernet>`_ (https://www.xmos.com/libraries/lib_ethernet)
* `lib_logging <https://www.xmos.com/libraries/lib_logging>`_ (https://www.xmos.com/libraries/lib_logging)
* `lib_spi <https://www.xmos.com/libraries/lib_spi>`_ (https://www.xmos.com/libraries/lib_spi)
* `lib_xassert <https://www.xmos.com/libraries/lib_xassert>`_ (https://www.xmos.com/libraries/lib_xassert)

****************
Third-party code
****************

The Silicon Labs WF200 driver uses the following third-party code, from pinned Git submodules:

* WFx FMAC driver: `SiliconLabs/wfx-fullMAC-driver <https://github.com/SiliconLabs/wfx-fullMAC-driver>`_,
  version ``v3.9.0``, in ``third_party/wfx-fullMAC-driver``. Apache License 2.0.
* WF200 firmware: `SiliconLabs/wfx-firmware <https://github.com/SiliconLabs/wfx-firmware>`_,
  version ``FW3.18.0``, in ``third_party/wfx-firmware``. Silicon Labs Master Software License
  Agreement: see ``third_party/wfx-firmware/LICENSE.md``.
* The WF200 Platform Data Set in ``lib_wifi/src/wf200/wf200_pds_brd8023a.h`` is from Silicon Labs,
  under the Apache License 2.0.

The files of this library are under the XMOS Public Licence in ``LICENSE.rst``.

*************************
Related application notes
*************************

* None

*******
Support
*******

This package is supported by XMOS Ltd. Issues can be raised against the software at
`www.xmos.com/support <https://www.xmos.com/support>`_ or using GitHub `issues <https://github.com/xmos/lib_wifi/issues>`_.
