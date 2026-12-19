set(LIB_NAME                lib_wifi)

set(LIB_VERSION             0.1.0)

# The Silicon Labs WFx FMAC driver is a git submodule of this repository.
# Paths are relative to this directory.
set(WFX_DRIVER_DIR          ../third_party/wfx-fullMAC-driver/wfx_fmac_driver)

if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/${WFX_DRIVER_DIR}/sl_wfx.c)
    message(FATAL_ERROR "lib_wifi: the WFx FMAC driver is missing from third_party/wfx-fullMAC-driver. "
                        "Run \"git submodule update --init\" in the lib_wifi repository.")
endif()

set(LIB_INCLUDES            api
                            src/wf200
                            ${WFX_DRIVER_DIR}
                            ${WFX_DRIVER_DIR}/bus
                            ${WFX_DRIVER_DIR}/firmware)

# Silicon Labs WF200 driver
set(LIB_XC_SRCS             src/wf200/wifi_wf200.xc
                            src/wf200/wf200_spi.xc)

set(LIB_C_SRCS              src/wf200/wf200_host.c
                            ${WFX_DRIVER_DIR}/sl_wfx.c
                            ${WFX_DRIVER_DIR}/bus/sl_wfx_bus.c
                            ${WFX_DRIVER_DIR}/bus/sl_wfx_bus_spi.c)

set(LIB_DEPENDENT_MODULES   "lib_ethernet(4.1.0)"
                            "lib_locks(2.3.2)"
                            "lib_logging(3.4.0)"
                            "lib_spi(4.0.0)"
                            "lib_xassert(4.3.2)")

# The WF200 is connected over SPI. Its Secure Link is not used.
set(LIB_COMPILER_FLAGS      -g
                            -O2
                            -Wall
                            -DSL_WFX_USE_SPI)

# Third-party driver sources are built without the stricter warnings used
# for this library's own sources.
set(WFX_DRIVER_FLAGS        -g -O2 -DSL_WFX_USE_SPI)
set(LIB_COMPILER_FLAGS_sl_wfx.c          ${WFX_DRIVER_FLAGS})
set(LIB_COMPILER_FLAGS_sl_wfx_bus.c      ${WFX_DRIVER_FLAGS})
set(LIB_COMPILER_FLAGS_sl_wfx_bus_spi.c  ${WFX_DRIVER_FLAGS})

set(LIB_OPTIONAL_HEADERS    wifi_conf.h)

XMOS_REGISTER_MODULE()
