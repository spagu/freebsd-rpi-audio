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
 * detaches, pwmaudio_play.c is the pcm channel and the DMA pump,
 * pwmaudio_mixer.c the volume control.
 */

#ifndef _PWMAUDIO_VAR_H_
#define	_PWMAUDIO_VAR_H_

#include "bcm_cm.h"

/* PWM registers (BCM2835 ARM Peripherals 9.6). */
#define	PWM_CTL			0x00
#define	 PWM_CTL_PWEN1		(1u << 0)
#define	 PWM_CTL_USEF1		(1u << 5)
#define	 PWM_CTL_CLRF		(1u << 6)
#define	 PWM_CTL_PWEN2		(1u << 8)
#define	 PWM_CTL_USEF2		(1u << 13)
#define	PWM_STA			0x04
#define	 PWM_STA_FULL1		(1u << 0)
#define	 PWM_STA_EMPT1		(1u << 1)
#define	 PWM_STA_ERRORS		0x1fc	/* WERR, RERR, GAPO1-4, BERR */
#define	 PWM_STA_GAPO12		0x030	/* GAPO1, GAPO2 */
#define	PWM_DMAC		0x08
#define	 PWM_DMAC_ENAB		(1u << 31)
#define	 PWM_DMAC_DEFAULT	0x0707	/* PANIC 7, DREQ 7: reset values */
#define	PWM_RNG1		0x10
#define	PWM_FIF1		0x18
#define	PWM_RNG2		0x20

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
#define	PWMAUDIO_RAMP_FRAMES	256	/* 5.3 ms at 48 kHz */
#define	PWMAUDIO_CB_BYTES	(PWMAUDIO_PERIODS * DMARING_CB_SIZE)
#define	PWMAUDIO_RING_BYTES	(PWMAUDIO_CB_BYTES + \
				 PWMAUDIO_PERIODS * PWMAUDIO_PERIOD_BYTES)

/*
 * The PWM clock and PWM registers as attach found them, put back at
 * detach so the firmware's own jack output finds the block as it left it.
 */
struct pwmaudio_saved {
	int			valid;
	uint32_t		cm_ctl;		/* CM_PWMCTL */
	uint32_t		cm_div;		/* CM_PWMDIV */
	uint32_t		ctl;		/* PWM CTL, DMAC, RNG1, RNG2 */
	uint32_t		dmac;
	uint32_t		rng1;
	uint32_t		rng2;
};

struct pwmaudio_softc {
	device_t		dev;
	struct mtx		lock;
	struct resource		*mem;		/* PWM registers */
	device_t		clkman;
	uint32_t		clock_hz;	/* what bcm2835_clkman set */
	struct bcm_cm		cm;		/* clock manager window */
	struct pwmaudio_saved	saved;		/* state found at attach */

	struct dmaring_ch	dma;		/* channel, registers mapped */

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
	unsigned int		level_left;	/* mixer levels, 0 to 100 */
	unsigned int		level_right;

	/* Counters, read-only sysctls. */
	uint64_t		callbacks;	/* pump passes that refilled */
	uint64_t		submitted;	/* periods written to the ring */
	uint64_t		retrieved;	/* periods the DMA finished */
	uint64_t		underruns;	/* passes with one period left */
	uint64_t		bad_cb;		/* CONBLK_AD outside the ring */
	uint64_t		dma_errors;	/* CS ERROR seen */
	uint64_t		gaps;		/* passes with GAPO1 or GAPO2 */
	uint64_t		gaps_first;	/* of those, first pass of a stream */
	uint64_t		gaps_stop;	/* streams whose stop found a gap */
	int			first_pass;	/* next pump pass is the first */
};

#define	PWMAUDIO_LOCK(sc)	mtx_lock(&(sc)->lock)
#define	PWMAUDIO_UNLOCK(sc)	mtx_unlock(&(sc)->lock)
#define	PWMAUDIO_ASSERT(sc)	mtx_assert(&(sc)->lock, MA_OWNED)

#define	PWM_READ(sc, r)		bus_read_4((sc)->mem, (r))
#define	PWM_WRITE(sc, r, v)	bus_write_4((sc)->mem, (r), (v))
#define	DMA_READ(sc, r)		DMARING_READ(&(sc)->dma, (r))

/* The pcm channel class, defined in pwmaudio_play.c. */
extern struct kobj_class pwmaudio_chan_class;

void	pwmaudio_hw_stop(struct pwmaudio_softc *sc);
int	pwmaudio_mixer_attach(struct pwmaudio_softc *sc);

#endif /* _PWMAUDIO_VAR_H_ */
