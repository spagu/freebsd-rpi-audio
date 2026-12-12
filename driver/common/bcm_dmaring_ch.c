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
 * A DMA channel for a ring of control blocks (bcm_dmaring.h): taken from
 * bcm_dma(4) so no other user gets it, its register window mapped here
 * because bcm_dma offers no call that starts a chain.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/rman.h>

#include <machine/bus.h>

#include <arm/broadcom/bcm2835/bcm2835_dma.h>
#include <arm/broadcom/bcm2835/bcm2835_vcbus.h>

#include "bcm_dmaring.h"

/*
 * Allocates a channel and maps its registers with tag bst.  The resource
 * list of bcm_dma0 holds the address of its node's reg, a VideoCore bus
 * address (0x7e007000); simplebus translates it only when the resource is
 * allocated, so it is turned into the ARM address here.  On error c may
 * hold a channel; dmaring_ch_free() releases whatever was taken.
 */
int
dmaring_ch_alloc(struct dmaring_ch *c, bus_space_tag_t bst, device_t dev)
{
	device_t dmadev;
	rman_res_t start;

	c->ch = BCM_DMA_CH_INVALID;
	c->mapped = 0;
	dmadev = devclass_get_device(devclass_find("bcm_dma"), 0);
	if (dmadev == NULL)
		return (ENXIO);
	start = bus_get_resource_start(dmadev, SYS_RES_MEMORY, 0);
	if (start == 0)
		return (ENXIO);
	start = VCBUS_TO_ARMC(start);
	c->ch = bcm_dma_allocate(BCM_DMA_CH_ANY);
	if (c->ch == BCM_DMA_CH_INVALID)
		return (EBUSY);
	c->bst = bst;
	if (bus_space_map(bst, start + c->ch * DMA_CH_SIZE, DMA_CH_SIZE, 0,
	    &c->bsh) != 0)
		return (ENXIO);
	c->mapped = 1;
	device_printf(dev, "DMA channel %d registers at 0x%jx\n", c->ch,
	    (uintmax_t)(start + c->ch * DMA_CH_SIZE));
	return (0);
}

/* Stops the channel, unmaps it and gives it back to bcm_dma. */
void
dmaring_ch_free(struct dmaring_ch *c)
{

	if (c->mapped) {
		dmaring_ch_stop(c);
		bus_space_unmap(c->bst, c->bsh, DMA_CH_SIZE);
		c->mapped = 0;
	}
	if (c->ch != BCM_DMA_CH_INVALID)
		bcm_dma_free(c->ch);
	c->ch = BCM_DMA_CH_INVALID;
}

/*
 * Starts the channel on the control block at bus address cb_bus.  The
 * channel is reset first: straight after bcm_dma_allocate() a start
 * without the reset left CONBLK_AD outside the ring (first self-test after
 * a load, 1 of 1 on the Pi 3 B).
 */
void
dmaring_ch_start(struct dmaring_ch *c, uint32_t cb_bus)
{

	DMARING_WRITE(c, DMA_CS, DMA_CS_RESET);
	DELAY(10);
	DMARING_WRITE(c, DMA_CONBLK_AD, cb_bus);
	DMARING_WRITE(c, DMA_CS, DMA_CS_ACTIVE);
}

/* Stops the channel: pause, abort the block, reset. */
void
dmaring_ch_stop(struct dmaring_ch *c)
{
	int i;

	DMARING_WRITE(c, DMA_CS, 0);
	for (i = 0; i < 100 && (DMARING_READ(c, DMA_CS) & DMA_CS_ACTIVE) != 0 &&
	    (DMARING_READ(c, DMA_CS) & DMA_CS_PAUSED) == 0; i++)
		DELAY(10);
	DMARING_WRITE(c, DMA_CS, DMA_CS_ABORT);
	DELAY(10);
	DMARING_WRITE(c, DMA_CS, DMA_CS_RESET);
}
