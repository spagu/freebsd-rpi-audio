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
 * Control blocks of a DMA ring; see bcm_dmaring.h.  No kernel or libc
 * calls, so the same file builds in the modules and in the host test.
 */

#include "bcm_dmaring.h"

/*
 * Transfer information of every block: source increments, 32-bit words,
 * destination fixed (the FIFO) and paced by the peripheral's DREQ, write
 * responses awaited, no interrupt (the driver polls CONBLK_AD).
 */
uint32_t
dmaring_ti(uint32_t dreq)
{

	return (DMARING_TI_WAIT_RESP | DMARING_TI_DEST_DREQ |
	    DMARING_TI_SRC_INC | (dreq << DMARING_TI_PERMAP_SHIFT));
}

/*
 * Builds a ring of n control blocks at bus address cb_bus: block i sends
 * period i (period_bytes bytes at data_bus + i * period_bytes) to the FIFO
 * at fifo_bus, paced by dreq, and names block i + 1 as the next; the last
 * names the first.
 */
void
dmaring_chain(struct dmaring_cb *cb, unsigned int n, uint32_t cb_bus,
    uint32_t data_bus, uint32_t period_bytes, uint32_t fifo_bus,
    uint32_t dreq)
{
	unsigned int i;

	for (i = 0; i < n; i++) {
		cb[i].ti = dmaring_ti(dreq);
		cb[i].src = data_bus + i * period_bytes;
		cb[i].dst = fifo_bus;
		cb[i].len = period_bytes;
		cb[i].stride = 0;
		cb[i].next = cb_bus + ((i + 1) % n) * DMARING_CB_SIZE;
		cb[i].pad[0] = 0;
		cb[i].pad[1] = 0;
	}
}

/*
 * Index of the block whose bus address the channel's CONBLK_AD holds, or
 * -1 when the address is not the start of one of the n blocks.
 */
int
dmaring_cb_index(uint32_t conblk, uint32_t cb_bus, unsigned int n)
{
	uint32_t off;

	if (conblk < cb_bus)
		return (-1);
	off = conblk - cb_bus;
	if (off % DMARING_CB_SIZE != 0 || off / DMARING_CB_SIZE >= n)
		return (-1);
	return ((int)(off / DMARING_CB_SIZE));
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
dmaring_to_fill(unsigned int play, unsigned int next_fill, unsigned int n)
{

	return ((play + n - next_fill) % n);
}
