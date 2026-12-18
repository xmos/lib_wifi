:orphan:

######################
lib_wifi: WiFi station
######################

:vendor: XMOS
:version: 0.1.0
:scope: Experimental
:description: WiFi station driver for the Silicon Labs WF200, with lib_ethernet compatible interfaces
:category: Networking
:keywords: WiFi, WF200, WFM200S, TCP, IP
:devices: xcore.ai

*******
Summary
*******

``lib_wifi`` connects an xcore.ai device to a WiFi network through a Silicon Labs WF200
(for example the WFM200S module on the XK-EVK-XU316 evaluation kit) over SPI.

The driver task serves the same interfaces as an ``lib_ethernet`` MAC: ``ethernet_cfg_if``,
``ethernet_rx_if`` and ``ethernet_tx_if``. A TCP/IP stack such as
`lib_xtcp <https://www.xmos.com/libraries/lib_xtcp>`_ connects to it in the same way as to an
Ethernet MAC. A further interface, ``wifi_ctrl_if``, scans for and connects to access points.

********
Features
********

* WiFi station (client) on the 2.4 GHz band, using the WF200 full MAC firmware
* Open, WEP, WPA, WPA2 and WPA3 personal security, chosen automatically from a scan
* ``lib_ethernet`` compatible ``ethernet_cfg_if``, ``ethernet_rx_if`` and ``ethernet_tx_if``
* Link up and down reported to the TCP/IP stack as the station connects and disconnects
* Scan results with SSID, BSSID, channel, signal strength and security
* Choice of antenna, including the U.FL connector of the XK-EVK-XU316
* WF200 firmware loaded from the flash data partition, so it does not occupy RAM
* Recovery from WF200 firmware errors by restarting the WF200
* Example application for the XK-EVK-XU316 with DHCP, DNS and a TCP echo server

************
Known issues
************

* Station mode only: access point mode is not supported.
* Power save is not used: the WF200 is kept awake.
* One ``ethernet_rx_if`` client is supported.
* The driver task blocks while the WF200 confirms a request, typically for less than a millisecond.
  Received frames are queued meanwhile.
* The Silicon Labs Secure Link (encryption of the SPI bus) is not used.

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

* `lib_ethernet <https://www.xmos.com/libraries/lib_ethernet>`_
* `lib_logging <https://www.xmos.com/libraries/lib_logging>`_
* `lib_spi <https://www.xmos.com/libraries/lib_spi>`_
* `lib_xassert <https://www.xmos.com/libraries/lib_xassert>`_

****************
Third-party code
****************

``lib_wifi`` builds the Silicon Labs WFx full MAC driver from a pinned Git submodule, and its
example uses the WF200 firmware from another.

* WFx FMAC driver: `SiliconLabs/wfx-fullMAC-driver <https://github.com/SiliconLabs/wfx-fullMAC-driver>`_,
  version ``v3.9.0``, in ``third_party/wfx-fullMAC-driver``. Apache License 2.0.
* WF200 firmware: `SiliconLabs/wfx-firmware <https://github.com/SiliconLabs/wfx-firmware>`_,
  version ``FW3.18.0``, in ``third_party/wfx-firmware``. Silicon Labs Master Software License
  Agreement: see ``third_party/wfx-firmware/LICENSE.md``.
* The WF200 Platform Data Set in ``lib_wifi/src/wf200_pds_brd8023a.h`` is from Silicon Labs,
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
