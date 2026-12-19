cmake_minimum_required(VERSION 3.21)
include($ENV{XMOS_CMAKE_PATH}/xcommon.cmake)
project(app_wifi_xk_evk_xu316)

set(APP_HW_TARGET           XK-EVK-XU316)

# LwIP options needed for the lib_xtcp build
set(LWIP_OPTS_PATH          "../lwip/contrib/ports/xmos/lib/standard")

include(${CMAKE_CURRENT_LIST_DIR}/../deps.cmake)

# The network name and passphrase are kept out of git in src/wifi_credentials.h
if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/src/wifi_credentials.h)
    message(FATAL_ERROR "app_wifi_xk_evk_xu316: copy src/wifi_credentials.h.example to "
                        "src/wifi_credentials.h and set your network's SSID and passphrase. "
                        "wifi_credentials.h is ignored by git; never commit it.")
endif()

# Antenna: 0 = PCB antenna (RF port 1), 1 = U.FL connector J17 (RF port 2),
# 4 = diversity. See wifi_antenna_t in wifi.h.
if(NOT DEFINED WIFI_ANTENNA)
    set(WIFI_ANTENNA 0)
endif()

# Set WIFI_TRACE=1 to print the messages from the WF200 and driver errors
if(NOT DEFINED WIFI_TRACE)
    set(WIFI_TRACE 0)
endif()
if(WIFI_TRACE)
    set(WIFI_TRACE_FLAGS -DWIFI_WF200_TRACE=1 -DSL_WFX_DEBUG_MASK=0x0001)
endif()

set(APP_COMPILER_FLAGS      -O2
                            -g
                            -Wall
                            -report
                            -lquadflash
                            -DWIFI_ANTENNA=${WIFI_ANTENNA}
                            ${WIFI_TRACE_FLAGS}
                            -DDEBUG_PRINT_ENABLE_APP=1
                            -DDEBUG_PRINT_ENABLE_LIB_WIFI=1
                            -DXASSERT_ENABLE_ASSERTIONS=1
                            -DXASSERT_ENABLE_DEBUG=1)

set(APP_XSCOPE_SRCS         src/config.xscope)

set(XMOS_SANDBOX_DIR        ${CMAKE_CURRENT_LIST_DIR}/../../..)

XMOS_REGISTER_APP()
