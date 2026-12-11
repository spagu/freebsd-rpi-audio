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
 * Shared state of bcm2835_pwmaudio: bcm2835_pwmaudio.c attaches and
 * detaches, pwmaudio_play.c is the pcm channel and the DMA pump.
 */

#ifndef _PWMAUDIO_VAR_H_
#define	_PWMAUDIO_VAR_H_

/* PWM registers (BCM2835 ARM Peripherals 9.6). */
#define	PWM_CTL			0x00
#define	 PWM_CTL_PWEN1		(1u << 0)
#define	 PWM_CTL_USEF1		(1u << 5)
#define	 PWM_CTL_CLRF		(1u << 6)
#define	 PWM_CTL_PWEN2		(1u << 8)
#define	 PWM_CTL_USEF2		(1u << 13)
#define	PWM_STA			0x04
#define	 PWM_STA_ERRORS		0x1fc	/* WERR, RERR, GAPO1-4, BERR */
#define	 PWM_STA_GAPO12		0x030	/* GAPO1, GAPO2 */
#define	PWM_DMAC		0x08
#define	 PWM_DMAC_ENAB		(1u << 31)
#define	 PWM_DMAC_DEFAULT	0x0707	/* PANIC 7, DREQ 7: reset values */
#define	PWM_RNG1		0x10
#define	PWM_FIF1		0x18
#define	PWM_RNG2		0x20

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

/* Clock asked of bcm2835_clkman: 500 MHz / 5 there. */
#define	PWMAUDIO_CLOCK_HZ	100000000
#define	PWMAUDIO_RATE_MIN	8000
#define	PWMAUDIO_RATE_MAX	48000
#define	PWMAUDIO_RATE_DEFAULT	48000

/* S16LE stereo: one period is one pcm block. */
#define	PWMAUDIO_FRAME_BYTES	4
#define	PWMAUDIO_PERIOD_FRAMES	512
#define	PWMAUDIO_PERIODS	4
#define	PWMAUDIO_BLKSZ		(PWMAUDIO_PERIOD_FRAMES * PWMAUDIO_FRAME_BYTES)
#define	PWMAUDIO_BUFSZ		(8 * PWMAUDIO_BLKSZ)
#define	PWMAUDIO_PERIOD_WORDS	(PWMAUDIO_PERIOD_FRAMES * 2)
#define	PWMAUDIO_PERIOD_BYTES	(PWMAUDIO_PERIOD_WORDS * 4)
#define	PWMAUDIO_CB_BYTES	(PWMAUDIO_PERIODS * 32)
#define	PWMAUDIO_RING_BYTES	(PWMAUDIO_CB_BYTES + \
				 PWMAUDIO_PERIODS * PWMAUDIO_PERIOD_BYTES)

struct pwmaudio_softc {
	device_t		dev;
	struct mtx		lock;
	struct resource		*mem;		/* PWM registers */
	device_t		clkman;
	uint32_t		clock_hz;	/* what bcm2835_clkman set */

	int			dma_ch;		/* from bcm_dma_allocate() */
	bus_space_tag_t		dma_bst;
	bus_space_handle_t	dma_bsh;	/* that channel's registers */
	int			dma_mapped;

	bus_dma_tag_t		ring_tag;
	bus_dmamap_t		ring_map;
	void			*ring;		/* control blocks, then periods */
	int			ring_loaded;
	uint32_t		cb_bus;		/* VideoCore bus addresses */
	uint32_t		data_bus;
	uint32_t		fifo_bus;

	struct pcm_channel	*channel;
	struct snd_dbuf		*buffer;
	struct callout		pump;
	uint32_t		rate;
	uint32_t		range;
	uint32_t		ptr;		/* pcm buffer offset copied up to */
	unsigned int		next_fill;	/* first period not refilled */
	int			running;

	/* Counters, read-only sysctls. */
	uint64_t		callbacks;	/* pump passes that refilled */
	uint64_t		submitted;	/* periods written to the ring */
	uint64_t		retrieved;	/* periods the DMA finished */
	uint64_t		underruns;	/* passes with one period left */
	uint64_t		bad_cb;		/* CONBLK_AD outside the ring */
	uint64_t		dma_errors;	/* CS ERROR seen */
	uint64_t		gaps;		/* passes with GAPO1 or GAPO2 */
};

#define	PWMAUDIO_LOCK(sc)	mtx_lock(&(sc)->lock)
#define	PWMAUDIO_UNLOCK(sc)	mtx_unlock(&(sc)->lock)
#define	PWMAUDIO_ASSERT(sc)	mtx_assert(&(sc)->lock, MA_OWNED)

#define	PWM_READ(sc, r)		bus_read_4((sc)->mem, (r))
#define	PWM_WRITE(sc, r, v)	bus_write_4((sc)->mem, (r), (v))
#define	DMA_READ(sc, r)		\
	bus_space_read_4((sc)->dma_bst, (sc)->dma_bsh, (r))
#define	DMA_WRITE(sc, r, v)	\
	bus_space_write_4((sc)->dma_bst, (sc)->dma_bsh, (r), (v))

/* The pcm channel class, defined in pwmaudio_play.c. */
extern struct kobj_class pwmaudio_chan_class;

void	pwmaudio_hw_stop(struct pwmaudio_softc *sc);

#endif /* _PWMAUDIO_VAR_H_ */
