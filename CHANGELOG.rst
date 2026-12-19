lib_wifi change log
===================

0.1.0
-----

  * ADDED: Device independent WiFi station API (wifi.h): driver tasks serve
    lib_ethernet compatible ethernet_cfg_if, ethernet_rx_if and
    ethernet_tx_if for use with lib_xtcp, and wifi_ctrl_if to scan, connect,
    disconnect, select the antenna and read the station status
  * ADDED: Driver for the Silicon Labs WF200 over SPI (wifi_wf200.h,
    wifi_wf200()), using the Silicon Labs WFx FMAC driver v3.9.0 and WF200
    firmware 3.18.0 (git submodules)
  * ADDED: Support for the XK-EVK-XU316 (xcore.ai evaluation kit) WFM200SA module,
    tested with a WPA2 / WPA3 transition mode access point: scan, connect,
    DHCP, DNS, ping and TCP
  * ADDED: tools/wf200_flash_image.py to write the WF200 firmware to the flash
    data partition
  * ADDED: wifi_wf200_flash_read() and wifi_wf200_flash_write_sector(), so
    that other tasks on the tile can use the flash data partition with
    wifi_wf200(): a lock prevents use of the flash by two tasks at a time
  * ADDED: Example application app_wifi_xk_evk_xu316
  * CHANGED: Build system is XCommon CMake
  * CHANGED: Licence is the XMOS Public Licence: Version 1
  * REMOVED: Broadcom WICED SDK driver for the Murata SN8000 (BCM43362) and its
    wifi_hal_if, wifi_network_config_if and xtcp_lwip_wifi() API. They remain
    in the git history before this release
  * REMOVED: Legacy XCommon (module_build_info) and xwaf (wscript) builds

  * Changes to dependencies:

    - lib_ethernet: 3.2.0 -> 4.1.0

    - lib_locks: Added dependency 2.3.2

    - lib_logging: 2.0.1 -> 3.4.0

    - lib_spi: Added dependency 4.0.0

    - lib_xassert: 2.0.1 -> 4.3.2

    - lib_crypto: Removed dependency

    - lib_filesystem: Removed dependency

    - lib_gpio: Removed dependency

    - lib_locks: Removed dependency

    - lib_otpinfo: Removed dependency

    - lib_xtcp: Removed dependency

0.0.2
-----

  * Update boot partition size in create_wifi_data_partion_image.py script to
    avoid sector alignment warning from xFLASH
  * Update test_simple_wifi run_wrapper host application to handle passwords
    containing semicolons and empty strings

0.0.1
-----

  * Initial development

  * Changes to dependencies:

    - lib_crypto: Added dependency 1.0.0

    - lib_ethernet: Added dependency 3.2.0

    - lib_filesystem: Added dependency 0.0.1

    - lib_gpio: Added dependency 1.0.1

    - lib_locks: Added dependency 2.0.2

    - lib_logging: Added dependency 2.0.1

    - lib_otpinfo: Added dependency 2.0.1

    - lib_xassert: Added dependency 2.0.1

    - lib_xtcp: Added dependency 5.1.0
