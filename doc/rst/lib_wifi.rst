######################
lib_wifi: WiFi station
######################

************
Introduction
************

``lib_wifi`` connects an xcore.ai device to a WiFi network as a station (client), through a
Silicon Labs WF200 connected over SPI. It supports the WFM200SA module on the XK-EVK-XU316
(xcore.ai evaluation kit).

The WF200 is a full MAC device: it runs the 802.11 protocol, including WPA2 and WPA3, in its own
firmware, and exchanges Ethernet II frames with the host. The driver task, ``wifi_wf200()``,
therefore serves the same interfaces as an Ethernet MAC from ``lib_ethernet``, and a TCP/IP stack
such as ``lib_xtcp`` connects to it unchanged.

The driver is built on the Silicon Labs WFx full MAC (FMAC) driver, which is a git submodule of
the repository in ``third_party/wfx-fullMAC-driver``.

``lib_wifi`` is intended to be used with `XCommon CMake <https://www.xmos.com/file/xcommon-cmake-documentation/?version=latest>`_,
the `XMOS` application build and dependency management system.

********
Hardware
********

On the XK-EVK-XU316 the WFM200SA module is connected to tile 0:

.. list-table::
   :header-rows: 1

   * - Signal
     - Port
     - XN name
   * - SPI clock
     - ``XS1_PORT_1L``
     - ``WIFI_CLK``
   * - SPI MOSI
     - ``XS1_PORT_1J``
     - ``WIFI_MOSI``
   * - SPI MISO
     - ``XS1_PORT_1M``
     - ``WIFI_MISO``
   * - SPI chip select
     - ``XS1_PORT_4F`` bit 1
     - ``WIFI_CS_N``
   * - Wake-up
     - ``XS1_PORT_4E`` bit 0
     - ``WIFI_WUP_RST_N``
   * - Reset
     - ``XS1_PORT_4E`` bit 1
     - ``WIFI_WUP_RST_N``
   * - Interrupt request
     - ``XS1_PORT_1I``
     - ``WIFI_WIRQ``

The QSPI flash, which holds the WF200 firmware, is also on tile 0, so ``wifi_wf200()`` runs on
tile 0. The TCP/IP stack and the application may run on either tile.

The module has two RF ports. RF port 1 drives the antenna on the PCB. RF port 2 goes to the U.FL
connector J17, for an external 2.4 GHz antenna. Select the antenna with ``WIFI_ANTENNA`` or
``wifi_ctrl_if`` ``set_antenna()``.

*****
Usage
*****

Dependencies
============

Add ``lib_wifi`` to ``APP_DEPENDENT_MODULES`` in the application's ``CMakeLists.txt``, specifying
the required version. The application must also link the flash library: add ``-lquadflash`` to
``APP_COMPILER_FLAGS``.

The Silicon Labs driver is a git submodule. `XCommon CMake` does not initialise the submodules of
the repositories it fetches: run ``git submodule update --init`` in ``lib_wifi`` (and in
``lib_xtcp``, which has ``lwIP`` as a submodule). The build stops with a message if the driver is
missing.

WF200 firmware
==============

The WF200 loads its firmware from the host each time it starts. ``lib_wifi`` reads it from the
flash data partition, so that it does not occupy RAM. The image in the data partition is the
magic bytes ``WFX0``, the length of the firmware as a little-endian word, then the firmware.

``tools/wf200_flash_image.py`` creates the image from ``third_party/wfx-firmware/wfm_wf200_C0.sec``
and writes it to the flash together with an application::

    python3 tools/wf200_flash_image.py --xe <application>.xe

This runs ``xflash --boot-partition-size 0x100000 --data wf200_firmware.wf200.bin <application>.xe``.
After this, an application may be run with ``xrun``: the firmware remains in the data partition.

The WF200 firmware is licensed by Silicon Labs under the Silicon Labs Master Software License
Agreement, in ``third_party/wfx-firmware/LICENSE.md``.

Tasks and interfaces
====================

.. code-block:: c

    ethernet_cfg_if i_cfg[1];
    ethernet_rx_if i_rx;
    ethernet_tx_if i_tx[1];
    wifi_ctrl_if i_wifi[1];
    xtcp_if i_xtcp[1];

    par {
      on tile[0]: wifi_wf200(i_cfg, 1, i_rx, i_tx, 1, i_wifi, 1, wifi_ports, flash_ports);
      on tile[1]: xtcp_lwip(i_xtcp, 1, null, i_cfg[0], i_rx, i_tx[0], ipconfig);
      on tile[1]: wifi_app(i_wifi[0]);
      on tile[1]: net_app(i_xtcp[0]);
    }

``wifi_wf200()`` uses one logical core. ``spi_master`` from ``lib_spi`` is called directly and
uses no further core.

The MAC address of the station is set by the TCP/IP stack through ``ethernet_cfg_if``
``set_macaddr()``: ``lib_xtcp`` sets the address which the application returns from
``xtcp_configure_mac()``. The WF200 is configured to use the same address.

Connecting
==========

``wifi_ctrl_if`` requests return straight away. Their outcome is reported as an event: the
client is notified with ``event_ready()`` and reads the event with ``get_event()``.

#. ``WIFI_EVENT_READY`` is reported when the WF200 firmware has started.
#. ``scan()`` starts a scan of all channels. ``WIFI_EVENT_SCAN_COMPLETE`` follows, after which
   ``get_scan_result()`` returns the access points found, strongest first.
#. ``connect()`` joins a network. With ``WIFI_SECURITY_AUTO`` the security mode is chosen from
   the last scan result for the SSID. ``WIFI_EVENT_CONNECTED`` or ``WIFI_EVENT_CONNECT_FAILED``
   follows.
#. When connected, the link is reported up to the TCP/IP stack, which starts DHCP if configured
   to. ``WIFI_EVENT_DISCONNECTED`` is reported, and the link down, if the connection is lost.
   The driver does not reconnect by itself: the application decides when to try again.

If the WF200 reports a firmware error, the driver reports ``WIFI_EVENT_ERROR`` and restarts it,
then reports ``WIFI_EVENT_READY`` again.

*************
Configuration
*************

``lib_wifi`` is configured at compile time, with ``-D`` options or in an optional ``wifi_conf.h``
in the application.

.. list-table::
   :header-rows: 1

   * - Define
     - Default
     - Meaning
   * - ``WIFI_ANTENNA``
     - ``WIFI_ANTENNA_1``
     - Antenna used when the WF200 starts (``wifi_antenna_t``).
   * - ``WIFI_MAX_SCAN_RESULTS``
     - 16
     - Access points kept from a scan.
   * - ``WIFI_RX_QUEUE_LEN``
     - 8
     - Received frames queued for the TCP/IP stack.
   * - ``WIFI_MAX_CTRL_CLIENTS``
     - 4
     - Maximum number of ``wifi_ctrl_if`` clients.
   * - ``WIFI_EVENT_QUEUE_LEN``
     - 8
     - Events queued for each ``wifi_ctrl_if`` client.
   * - ``WIFI_WF200_SPI_CLOCK_DIVISOR``
     - 1
     - SPI clock: 100 MHz / (4 x divisor), so 25 MHz. 0 gives 50 MHz.
   * - ``WIFI_WF200_SPI_SAMPLE_DELAY``
     - 0
     - MISO sample point, a ``spi_master_sample_delay_t`` value from ``lib_spi``.
   * - ``WIFI_WF200_FW_OFFSET``
     - 0
     - Offset of the firmware image in the flash data partition.

Debug output from the driver is enabled with ``-DDEBUG_PRINT_ENABLE_LIB_WIFI=1``.
Passphrases are never printed.

*******
Example
*******

``examples/app_wifi_xk_evk_xu316`` scans, connects to the network in ``wifi_credentials.h``,
reconnects if the connection is lost, gets an address by DHCP, looks up ``api.spotify.com`` and
runs a TCP echo server on port 15534.

#. Copy ``src/wifi_credentials.h.example`` to ``src/wifi_credentials.h`` and set the SSID and
   passphrase. ``wifi_credentials.h`` is ignored by git.
#. Build::

       cd examples
       cmake -G "Unix Makefiles" -B build
       xmake -C build

   Add ``-DWIFI_ANTENNA=1`` to the ``cmake`` command to use an external antenna on J17.
#. Write the application and the WF200 firmware to flash::

       python3 ../tools/wf200_flash_image.py --xe app_wifi_xk_evk_xu316/bin/app_wifi_xk_evk_xu316.xe

#. Run with ``xrun --xscope app_wifi_xk_evk_xu316/bin/app_wifi_xk_evk_xu316.xe``, or reset the
   board to boot from flash.

When the board reports its IP address, ``ping`` it, or connect to the echo server with
``nc <address> 15534``.

*************
API reference
*************

.. doxygenfile:: wifi.h
