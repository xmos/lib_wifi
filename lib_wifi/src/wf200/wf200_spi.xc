// Copyright 2026 XMOS LIMITED.
// This Software is subject to the terms of the XMOS Public Licence: Version 1.
#include <xs1.h>
#include <stdint.h>
#include <stddef.h>
#include "spi.h"
#include "wf200_spi.h"

/* Delays in 100 MHz reference clock ticks. The WF200 needs no more than a few
 * nanoseconds between chip select and clock (datasheet); these are generous. */
#define WF200_CS_TO_CLK_TICKS  (2)
#define WF200_CLK_TO_CS_TICKS  (2)
#define WF200_CS_TO_CS_TICKS   (2)

static spi_master_t spi_ctx;
static spi_master_device_t spi_dev;

void wf200_spi_init(unsigned clk, unsigned p_cs, unsigned cs_bit,
                    unsigned p_sclk, unsigned p_mosi, unsigned p_miso,
                    unsigned clock_divisor, unsigned sample_delay)
{
  unsafe {
    spi_master_init(&spi_ctx, (xclock_t)clk, (port_t)p_cs, (port_t)p_sclk,
                    (port_t)p_mosi, (port_t)p_miso);
    spi_master_device_init(&spi_dev, &spi_ctx, cs_bit,
                           0, 0, // SPI mode 0: CPOL = 0, CPHA = 0
                           spi_master_source_clock_ref,
                           clock_divisor,
                           (spi_master_sample_delay_t)sample_delay,
                           0, // MISO pad delay
                           WF200_CS_TO_CLK_TICKS,
                           WF200_CLK_TO_CS_TICKS,
                           WF200_CS_TO_CS_TICKS);
  }
}

void wf200_spi_cs_assert(void)
{
  unsafe {
    spi_master_start_transaction(&spi_dev);
  }
}

void wf200_spi_cs_deassert(void)
{
  unsafe {
    spi_master_end_transaction(&spi_dev);
  }
}

void wf200_spi_transfer(const uint8_t * unsafe data_out, uint8_t * unsafe data_in, unsigned len)
{
  unsafe {
    spi_master_transfer(&spi_dev, (uint8_t * unsafe)data_out, data_in, len);
  }
}
