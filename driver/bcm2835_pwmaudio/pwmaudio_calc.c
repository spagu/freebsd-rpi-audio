/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/*
 * Kernel-independent helpers of bcm2835_pwmaudio; see pwmaudio_calc.h.
 * No kernel or libc calls, so the same file builds in the module and in
 * the host test.
 */

#include "pwmaudio_calc.h"

/*
 * PWM range (clock cycles per sample of one channel) for a sample rate:
 * clock_hz / rate rounded to the nearest integer.  Both channels share the
 * FIFO in lock step with the same range (9.6, FIF1), so one frame takes
 * range cycles per channel.  Returns 0 when the rate is 0 or the range
 * would be below PWMAUDIO_RANGE_MIN.
 */
uint32_t
pwmaudio_range(uint32_t clock_hz, uint32_t rate)
{
	uint32_t range;

	if (rate == 0)
		return (0);
	range = (uint32_t)(((uint64_t)clock_hz + rate / 2) / rate);
	if (range < PWMAUDIO_RANGE_MIN)
		return (0);
	return (range);
}

/* Sample rate a range gives, rounded to the nearest Hz; 0 for range 0. */
uint32_t
pwmaudio_rate(uint32_t clock_hz, uint32_t range)
{

	if (range == 0)
		return (0);
	return ((uint32_t)(((uint64_t)clock_hz + range / 2) / range));
}

/*
 * FIFO word for a signed 16-bit sample: the number of high cycles out of
 * range (PWM mode, MSEN 0).  -32768 gives 0, 0 gives range / 2, 32767
 * gives range - 1.
 */
uint32_t
pwmaudio_word(int16_t sample, uint32_t range)
{

	return ((uint32_t)(((uint64_t)((int32_t)sample + 32768) * range) >>
	    16));
}

/* Converts n interleaved samples into n FIFO words. */
void
pwmaudio_convert(uint32_t *dst, const int16_t *src, size_t n, uint32_t range)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = pwmaudio_word(src[i], range);
}

/* Fills n FIFO words with the word of sample 0. */
void
pwmaudio_silence(uint32_t *dst, size_t n, uint32_t range)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = pwmaudio_word(0, range);
}

/*
 * Transfer information of every block: source increments, 32-bit words,
 * destination fixed (the FIFO) and paced by the PWM DREQ, write responses
 * awaited, no interrupt (the driver polls the control block address).
 */
uint32_t
pwmaudio_ti(void)
{

	return (PWMAUDIO_TI_WAIT_RESP | PWMAUDIO_TI_DEST_DREQ |
	    PWMAUDIO_TI_SRC_INC |
	    ((uint32_t)PWMAUDIO_DREQ_PWM << PWMAUDIO_TI_PERMAP_SHIFT));
}

/*
 * Builds a ring of n control blocks at bus address cb_bus: block i sends
 * period i (period_bytes bytes at data_bus + i * period_bytes) to the FIFO
 * at fifo_bus and names block i + 1 as the next; the last names the first.
 */
void
pwmaudio_chain(struct pwmaudio_cb *cb, unsigned int n, uint32_t cb_bus,
    uint32_t data_bus, uint32_t period_bytes, uint32_t fifo_bus)
{
	unsigned int i;

	for (i = 0; i < n; i++) {
		cb[i].ti = pwmaudio_ti();
		cb[i].src = data_bus + i * period_bytes;
		cb[i].dst = fifo_bus;
		cb[i].len = period_bytes;
		cb[i].stride = 0;
		cb[i].next = cb_bus +
		    ((i + 1) % n) * (uint32_t)sizeof(struct pwmaudio_cb);
		cb[i].pad[0] = 0;
		cb[i].pad[1] = 0;
	}
}

/*
 * Index of the block whose bus address the channel's CONBLK_AD holds, or
 * -1 when the address is not the start of one of the n blocks.
 */
int
pwmaudio_cb_index(uint32_t conblk, uint32_t cb_bus, unsigned int n)
{
	uint32_t off;

	if (conblk < cb_bus)
		return (-1);
	off = conblk - cb_bus;
	if (off % sizeof(struct pwmaudio_cb) != 0)
		return (-1);
	if (off / sizeof(struct pwmaudio_cb) >= n)
		return (-1);
	return ((int)(off / sizeof(struct pwmaudio_cb)));
}

/*
 * Periods to refill when the DMA plays period play and next_fill is the
 * first period not yet refilled: those from next_fill up to, not
 * including, play.  The driver refills all but the playing one, so a
 * result of n - 1 means only the playing period was left ahead of the
 * DMA.  A whole ring passed between two looks reads as 0 and cannot be
 * told apart.
 */
unsigned int
pwmaudio_to_fill(unsigned int play, unsigned int next_fill, unsigned int n)
{

	return ((play + n - next_fill) % n);
}
