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
 * A cyclic ring of DMA control blocks that feeds one peripheral FIFO,
 * shared by bcm2835_pwmaudio and bcm2835_i2s.  bcm_dma(4) runs one control
 * block per transfer and has no chain; a ring lets the channel go on from
 * the last period to the first without a gap.  Layouts: BCM2835 ARM
 * Peripherals, chapter 4.
 *
 *   bcm_dmaring.c     control blocks, no kernel calls (host-tested by
 *                     tests/dmaring-test.sh)
 *   bcm_dmaring_ch.c  a channel from bcm_dma with its registers mapped by
 *                     the driver, start and stop (kernel only)
 *
 * The blocks have no INTEN: bcm_dma's interrupt handler acknowledges with
 * CS = INT | END, which also clears ACTIVE and would pause the channel.
 * Drivers poll CONBLK_AD from a callout instead.
 */

#ifndef _BCM_DMARING_H_
#define	_BCM_DMARING_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/bus.h>
#include <machine/bus.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

/* Transfer information bits of a control block (4.2.1.2, TI). */
#define	DMARING_TI_WAIT_RESP	(1u << 3)
#define	DMARING_TI_DEST_DREQ	(1u << 6)
#define	DMARING_TI_SRC_INC	(1u << 8)
#define	DMARING_TI_PERMAP_SHIFT	16

/* One DMA control block: 8 words, 32-byte aligned (4.2.1.1). */
struct dmaring_cb {
	uint32_t	ti;
	uint32_t	src;
	uint32_t	dst;
	uint32_t	len;
	uint32_t	stride;
	uint32_t	next;
	uint32_t	pad[2];
};

#define	DMARING_CB_SIZE		32

uint32_t	dmaring_ti(uint32_t dreq);
void		dmaring_chain(struct dmaring_cb *cb, unsigned int n,
		    uint32_t cb_bus, uint32_t data_bus, uint32_t period_bytes,
		    uint32_t fifo_bus, uint32_t dreq);
int		dmaring_cb_index(uint32_t conblk, uint32_t cb_bus,
		    unsigned int n);
unsigned int	dmaring_to_fill(unsigned int play, unsigned int next_fill,
		    unsigned int n);

#ifdef _KERNEL
/* Registers of one DMA channel (4.2.1.2). */
#define	DMA_CS			0x00
#define	 DMA_CS_ACTIVE		(1u << 0)
#define	 DMA_CS_PAUSED		(1u << 4)
#define	 DMA_CS_ERROR		(1u << 8)
#define	 DMA_CS_ABORT		(1u << 30)
#define	 DMA_CS_RESET		(1u << 31)
#define	DMA_CONBLK_AD		0x04
#define	DMA_DEBUG		0x20
#define	DMA_CH_SIZE		0x100

/* A channel from bcm_dma and its mapped register window. */
struct dmaring_ch {
	int			ch;	/* BCM_DMA_CH_INVALID when none */
	bus_space_tag_t		bst;
	bus_space_handle_t	bsh;
	int			mapped;
};

#define	DMARING_READ(c, r)	bus_space_read_4((c)->bst, (c)->bsh, (r))
#define	DMARING_WRITE(c, r, v)	\
	bus_space_write_4((c)->bst, (c)->bsh, (r), (v))

int	dmaring_ch_alloc(struct dmaring_ch *c, bus_space_tag_t bst,
	    device_t dev);
void	dmaring_ch_free(struct dmaring_ch *c);
void	dmaring_ch_start(struct dmaring_ch *c, uint32_t cb_bus);
void	dmaring_ch_stop(struct dmaring_ch *c);
#endif /* _KERNEL */

#endif /* _BCM_DMARING_H_ */
