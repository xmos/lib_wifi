// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#ifndef WF200_SPI_H_
#define WF200_SPI_H_

/*
 * SPI master for the WF200 host interface, built on the lib_spi C SPI master.
 * The lib_spi header spi.h can only be included from xC, so the C host layer
 * reaches the SPI master through these functions.
 */

#include <stdint.h>

/** Initialise the SPI master and the WF200 device (SPI mode 0).
 *  The arguments are resource IDs of the clock block and ports. */
void wf200_spi_init(unsigned clk, unsigned p_cs, unsigned cs_bit,
                    unsigned p_sclk, unsigned p_mosi, unsigned p_miso,
                    unsigned clock_divisor, unsigned sample_delay);

/** Assert chip select. */
void wf200_spi_cs_assert(void);

/** Deassert chip select. */
void wf200_spi_cs_deassert(void);

/** Transfer len bytes. Either data_out or data_in may be NULL. */
#ifdef __XC__
void wf200_spi_transfer(const uint8_t * unsafe data_out, uint8_t * unsafe data_in, unsigned len);
#else
void wf200_spi_transfer(const uint8_t *data_out, uint8_t *data_in, unsigned len);
#endif

#endif // WF200_SPI_H_
