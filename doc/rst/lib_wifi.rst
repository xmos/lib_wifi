######################
lib_wifi: WiFi station
######################

************
Introduction
************

``lib_wifi`` connects an XCORE device to a WiFi network as a station (client).

A driver task for the WiFi device serves the same interfaces as an Ethernet MAC from
``lib_ethernet``: ``ethernet_cfg_if``, ``ethernet_rx_if`` and ``ethernet_tx_if``. A TCP/IP stack
such as ``lib_xtcp`` therefore connects to it unchanged. Every driver also serves a common control
interface, ``wifi_ctrl_if``, which scans for and connects to access points, so an application
controls the station in the same way whichever WiFi device is used.

Supported WiFi devices:

.. list-table::
   :header-rows: 1

   * - Device
     - Driver task
     - Header
     - Host interface
   * - Silicon Labs WF200 / WFM200S
     - ``wifi_wf200()``
     - ``wifi_wf200.h``
     - SPI

``lib_wifi`` is intended to be used with `XCommon CMake <https://www.xmos.com/file/xcommon-cmake-documentation/?version=latest>`_,
the `XMOS` application build and dependency management system.

*****
Usage
*****

Dependencies
============

Add ``lib_wifi`` to ``APP_DEPENDENT_MODULES`` in the application's ``CMakeLists.txt``, specifying
the required version. An application includes ``wifi.h``, which includes the header of each
driver.

Some drivers use code from a git submodule of the repository. `XCommon CMake` fetches submodules
along with the library. In a copy of the repository made by hand, run
``git submodule update --init`` (``lib_xtcp`` likewise has ``lwIP`` as a submodule). The build
stops with a message if a submodule is missing.

Tasks and interfaces
====================

The driver task runs on the tile to which the WiFi device is connected. The TCP/IP stack and the
application may run on either tile. For example, with the WF200 driver:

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

Frames on ``ethernet_rx_if`` and ``ethernet_tx_if`` are Ethernet II frames. One ``ethernet_rx_if``
client is supported.

The MAC address of the station is set by the TCP/IP stack through ``ethernet_cfg_if``
``set_macaddr()``: ``lib_xtcp`` sets the address which the application returns from
``xtcp_configure_mac()``. The driver configures the WiFi device to use the same address.

Connecting
==========

``wifi_ctrl_if`` requests return straight away. Their outcome is reported as an event: the
client is notified with ``event_ready()`` and reads the event with ``get_event()``.

#. ``WIFI_EVENT_READY`` is reported when the WiFi device has started.
#. ``scan()`` starts a scan of all channels. ``WIFI_EVENT_SCAN_COMPLETE`` follows, after which
   ``get_scan_result()`` returns the access points found, strongest first.
#. ``connect()`` joins a network. With ``WIFI_SECURITY_AUTO`` the security mode is chosen from
   the last scan result for the SSID. ``WIFI_EVENT_CONNECTED`` or ``WIFI_EVENT_CONNECT_FAILED``
   follows.
#. When connected, the link is reported up to the TCP/IP stack on ``ethernet_rx_if`` (as an
   ``ETH_IF_STATUS`` packet), and the stack starts DHCP if configured to. If the connection is
   lost, ``WIFI_EVENT_DISCONNECTED`` is reported and the link reported down. The driver does not
   reconnect by itself: the application decides when to try again.

If the WiFi device reports an error, the driver reports ``WIFI_EVENT_ERROR`` and restarts it,
then reports ``WIFI_EVENT_READY`` again.

*************
Configuration
*************

``lib_wifi`` is configured at compile time, with ``-D`` options or in an optional ``wifi_conf.h``
in the application. These options apply to all drivers:

.. list-table::
   :header-rows: 1

   * - Define
     - Default
     - Meaning
   * - ``WIFI_ANTENNA``
     - ``WIFI_ANTENNA_1``
     - Antenna configuration used when the WiFi device starts (``wifi_antenna_t``).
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

Debug output from the drivers is enabled with ``-DDEBUG_PRINT_ENABLE_LIB_WIFI=1``.
Passphrases are never printed.

****************************
Silicon Labs WF200 driver
****************************

The WF200 is a full MAC device: it runs the 802.11 protocol, including WPA2, in its own
firmware. ``wifi_wf200()`` drives it over SPI using the Silicon Labs WFx full MAC (FMAC) driver,
a git submodule in ``third_party/wfx-fullMAC-driver``. It uses one logical core; the SPI master
from ``lib_spi`` is called directly and uses no further core.

The application must link the flash library: add ``-lquadflash`` to ``APP_COMPILER_FLAGS``.

Hardware
========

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
tile 0.

The module has two RF ports. RF port 1 (``WIFI_ANTENNA_1``) drives the antenna on the PCB. RF
port 2 (``WIFI_ANTENNA_2``) goes to the U.FL connector J17, for an external 2.4 GHz antenna.

Firmware
========

The WF200 loads its firmware from the host each time it starts. The driver reads it from the
flash data partition, so that it does not occupy RAM. The image in the data partition is the
magic bytes ``WFX0``, the length of the firmware as a little-endian word, then the firmware.

``tools/wf200_flash_image.py`` creates the image from ``third_party/wfx-firmware/wfm_wf200_C0.sec``
and writes it to the flash together with an application::

    python3 tools/wf200_flash_image.py --xe <application>.xe

This runs ``xflash --boot-partition-size 0x100000 <application>.xe --data wf200_firmware.wf200.bin``.
If more than one xTAG is connected, add ``--adapter-id <id>`` (see ``xrun -l``).
After this, an application may be run with ``xrun``: the firmware remains in the data partition.

The WF200 firmware is licensed by Silicon Labs under the Silicon Labs Master Software License
Agreement, in ``third_party/wfx-firmware/LICENSE.md``.

Sharing the flash
-----------------

``wifi_wf200()`` reads the firmware each time it starts or restarts the WF200, for example
after bus errors. Another task that uses the flash at the same time can corrupt the read, or
send a wrong command to the flash. Other tasks on the same tile must thus use these functions,
which take a lock that ``wifi_wf200()`` also takes:

* ``wifi_wf200_flash_read()`` reads from the data partition.
* ``wifi_wf200_flash_write_sector()`` erases one sector of the data partition and writes to it.
  It refuses a sector that overlaps the firmware image.

Both return an error until ``wifi_wf200()`` has started. They can wait for a firmware load to
complete. Keep application data away from the firmware image, which takes about 312 KB from
``WIFI_WF200_FW_OFFSET``. With XTC Tools 15.3.1, ``xflash --data`` erases only the sectors that
the new data image needs, so data after the firmware image is kept when the flash is written
again.

Configuration
=============

.. list-table::
   :header-rows: 1

   * - Define
     - Default
     - Meaning
   * - ``WIFI_WF200_SPI_CLOCK_DIVISOR``
     - 1
     - SPI clock: 100 MHz / (4 x divisor), so 25 MHz. 0 gives 50 MHz.
   * - ``WIFI_WF200_SPI_SAMPLE_DELAY``
     - 0
     - MISO sample point, a ``spi_master_sample_delay_t`` value from ``lib_spi``.
   * - ``WIFI_WF200_FW_OFFSET``
     - 0
     - Offset of the firmware image in the flash data partition.
   * - ``WIFI_WF200_TRACE``
     - 0
     - Print each control message from the WF200. The example's ``-DWIFI_TRACE=1`` sets this
       and the Silicon Labs driver's error logging.

Limitations
===========

* WPA3 personal (SAE) is not supported. The WF200 firmware has always asked the host to carry out
  the SAE exchange (since WPA3 support was added in firmware 3.10) (``SL_WFX_EXT_AUTH_IND``), which the driver does not do. With
  ``WIFI_SECURITY_AUTO`` the driver uses WPA2 on networks that also offer it (WPA3 transition
  mode); a connection to a WPA3-only network fails with ``WIFI_EVENT_CONNECT_FAILED``.
* Power save is not used: the WF200 is kept awake.
* The Silicon Labs Secure Link (encryption of the SPI bus) is not used.
* The driver task blocks while the WF200 confirms a request, typically for less than a
  millisecond. Received frames are queued meanwhile.
* Multicast MAC address filters from ``ethernet_cfg_if`` are not passed to the WF200, so
  multicast frames (for example mDNS) are not received.

*******
Example
*******

``examples/app_wifi_xk_evk_xu316`` uses the WF200 driver on the XK-EVK-XU316. It scans, connects
to the network in ``wifi_credentials.h``, reconnects if the connection is lost, gets an address
by DHCP, looks up ``api.spotify.com`` and runs a TCP echo server on port 15534.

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

.. doxygenfile:: wifi_wf200.h
