// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef WIFI_WF200_H_
#define WIFI_WF200_H_

/**
 * \file wifi_wf200.h
 * \brief WiFi station driver for the Silicon Labs WF200 (and WFM200S module)
 *        connected over SPI.
 *
 * On the XK-EVK-XU316 RF port 1 (WIFI_ANTENNA_1) is the PCB antenna and RF
 * port 2 (WIFI_ANTENNA_2) is the U.FL connector J17.
 *
 * Applications normally include wifi.h, which includes this header.
 */

#include <quadflash.h>
#include "wifi.h"

#ifndef WIFI_WF200_SPI_CLOCK_DIVISOR
/** SPI clock divisor applied to the 100 MHz reference clock. SCLK is
 *  100 / (4 * divisor) MHz, or 50 MHz when the divisor is 0. */
#define WIFI_WF200_SPI_CLOCK_DIVISOR (1)
#endif

#ifndef WIFI_WF200_SPI_SAMPLE_DELAY
/** MISO sample delay, a value of spi_master_sample_delay_t from lib_spi. */
#define WIFI_WF200_SPI_SAMPLE_DELAY (0)
#endif

#ifndef WIFI_WF200_FW_OFFSET
/** Offset in bytes of the WF200 firmware image within the flash data
 *  partition. */
#define WIFI_WF200_FW_OFFSET        (0)
#endif

#ifndef WIFI_WF200_TRACE
/** Set to 1 to print each control message received from the WF200 (with
 *  -DDEBUG_PRINT_ENABLE_LIB_WIFI=1). */
#define WIFI_WF200_TRACE            (0)
#endif

/** Magic number at the start of the WF200 firmware image in flash: the bytes
 *  'W', 'F', 'X', '0' read as a little-endian word. The magic is followed by
 *  the firmware length as a little-endian word, then the firmware itself. */
#define WIFI_WF200_FW_MAGIC         (0x30584657)

/** Ports and settings for the WF200 host interface. All ports must be on
 *  the tile which runs wifi_wf200(). */
typedef struct wifi_wf200_ports_t {
#ifdef __XC__
  port     p_sclk;    /**< 1-bit SPI clock port. */
  port     p_mosi;    /**< 1-bit SPI MOSI port. */
  port     p_miso;    /**< 1-bit SPI MISO port. */
  port     p_cs;      /**< Port with the SPI chip select (active low). */
  port     p_wup_rst; /**< Port with the WF200 wake-up and reset (active low) pins. */
  port     p_wirq;    /**< 1-bit port with the WF200 interrupt request pin. */
  clock    clk;       /**< Clock block for the SPI. */
#else
  unsigned p_sclk;
  unsigned p_mosi;
  unsigned p_miso;
  unsigned p_cs;
  unsigned p_wup_rst;
  unsigned p_wirq;
  unsigned clk;
#endif
  unsigned cs_bit;    /**< Bit of p_cs connected to the chip select. */
  unsigned wup_bit;   /**< Bit of p_wup_rst connected to the wake-up pin. */
  unsigned rst_bit;   /**< Bit of p_wup_rst connected to the reset pin. */
} wifi_wf200_ports_t;

#if defined(__XC__) || defined(__DOXYGEN__)

/** WF200 WiFi station driver task.
 *
 *  The task loads the WF200 firmware from the flash data partition, then
 *  serves its interfaces. The ethernet_cfg_if, ethernet_rx_if and
 *  ethernet_tx_if interfaces behave like those of an Ethernet MAC: frames are
 *  Ethernet II frames, and link up/down is reported on ethernet_rx_if as an
 *  ETH_IF_STATUS packet when the station connects or disconnects.
 *
 *  The MAC address of the station is set with ethernet_cfg_if set_macaddr().
 *  Until it is set, the factory MAC address of the WF200 is used.
 *
 *  The application must link libquadflash (-lquadflash).
 *
 *  \param i_cfg        Ethernet configuration interfaces.
 *  \param n_cfg        Number of configuration interfaces.
 *  \param i_rx         Ethernet receive interface (one client).
 *  \param i_tx         Ethernet transmit interfaces.
 *  \param n_tx         Number of transmit interfaces.
 *  \param i_ctrl       WiFi control interfaces.
 *  \param n_ctrl       Number of control interfaces, at most WIFI_MAX_CTRL_CLIENTS.
 *  \param ports        WF200 host interface ports.
 *  \param flash_ports  Ports of the QSPI flash which holds the WF200 firmware.
 */
void wifi_wf200(server ethernet_cfg_if i_cfg[n_cfg], static const unsigned n_cfg,
                server ethernet_rx_if i_rx,
                server ethernet_tx_if i_tx[n_tx], static const unsigned n_tx,
                server wifi_ctrl_if i_ctrl[n_ctrl], static const unsigned n_ctrl,
                wifi_wf200_ports_t &ports,
                fl_QSPIPorts &flash_ports);

#endif // __XC__ || __DOXYGEN__

/** Read from the flash data partition.
 *
 *  For other tasks on the tile that runs wifi_wf200(). wifi_wf200() reads
 *  the WF200 firmware from the flash whenever it starts or restarts the
 *  WF200. This function takes a lock, so that two tasks do not use the
 *  flash at the same time. It can wait for a firmware load to complete.
 *
 *  \param offset  Offset in bytes in the data partition.
 *  \param size    Number of bytes to read.
 *  \param dst     Array to fill with the data.
 *  \returns 0 on success; non-zero if wifi_wf200() has not started yet or
 *           the read failed.
 */
int wifi_wf200_flash_read(unsigned offset, unsigned size, unsigned char dst[]);

/** Erase one sector of the flash data partition and write data to it.
 *
 *  For other tasks on the tile that runs wifi_wf200(), with the same lock as
 *  wifi_wf200_flash_read(). Bytes of the sector after \p size are left
 *  erased (0xFF).
 *
 *  \param offset  Offset in bytes in the data partition of the start of a
 *                 sector. The sector must not overlap the WF200 firmware
 *                 image.
 *  \param size    Number of bytes to write, at most the sector size.
 *  \param src     The data.
 *  \returns 0 on success; non-zero if wifi_wf200() has not started yet, the
 *           offset is not the start of a sector, the sector overlaps the
 *           firmware image or the write failed.
 */
int wifi_wf200_flash_write_sector(unsigned offset, unsigned size, const unsigned char src[]);

#endif // WIFI_WF200_H_
