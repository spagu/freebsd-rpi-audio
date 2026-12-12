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
 * Playback of bcm2835_pwmaudio: the pcm channel methods, the start and
 * stop of the PWM block and its DMA channel, and the pump.
 *
 * The DMA runs a ring of PWMAUDIO_PERIODS control blocks without
 * interrupts.  A callout (the pump) reads which block the channel is on,
 * converts the next pcm blocks into the periods the DMA has left, and then
 * calls chn_intr().  Lock order: pcm channel lock, then sc->lock; the pump
 * drops sc->lock before chn_intr().
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>

#include <dev/sound/pcm/sound.h>

#include "bcm_dmaring.h"
#include "pwmaudio_calc.h"
#include "pwmaudio_var.h"

#include "channel_if.h"

static uint32_t pwmaudio_fmt[] = {
	SND_FORMAT(AFMT_S16_LE, 2, 0),
	0
};

static struct pcmchan_caps pwmaudio_caps = {
	PWMAUDIO_RATE_MIN, PWMAUDIO_RATE_MAX, pwmaudio_fmt, 0
};

static void	pwmaudio_pump(void *arg);

/* Ticks between two pump passes: a quarter of a period, at least 1. */
static int
pwmaudio_pump_ticks(struct pwmaudio_softc *sc)
{

	return (imax(1, hz * PWMAUDIO_PERIOD_FRAMES / (int)sc->rate / 4));
}

/*
 * Converts the pcm block at sc->ptr into period idx at the mixer levels and
 * moves sc->ptr on.
 */
static void
pwmaudio_fill(struct pwmaudio_softc *sc, unsigned int idx)
{
	uint32_t *words;

	PWMAUDIO_ASSERT(sc);
	words = (uint32_t *)((char *)sc->ring + PWMAUDIO_CB_BYTES) +
	    idx * PWMAUDIO_PERIOD_WORDS;
	pwmaudio_convert(words, (const int16_t *)(sc->buffer->buf + sc->ptr),
	    PWMAUDIO_PERIOD_WORDS, sc->range, sc->level_left, sc->level_right);
	sc->ptr = (sc->ptr + PWMAUDIO_BLKSZ) % sc->buffer->bufsize;
	sc->submitted++;
}

/*
 * Writes a ramp down from silence to the idle output into the FIFO by CPU
 * (the DMA is stopped first) and waits until the FIFO has played it, so
 * that switching the channels off does not click.  About
 * PWMAUDIO_RAMP_FRAMES frames of busy wait, with the locks held.
 */
static void
pwmaudio_ramp_down(struct pwmaudio_softc *sc)
{
	uint32_t *ramp;
	unsigned int i;
	int t;

	PWMAUDIO_ASSERT(sc);
	if ((PWM_READ(sc, PWM_STA) & PWM_STA_GAPO12) != 0)
		sc->gaps_stop++;
	PWM_WRITE(sc, PWM_DMAC, PWM_DMAC_DEFAULT);
	dmaring_ch_stop(&sc->dma);
	/* Period 0 of the ring is free once the DMA has stopped. */
	ramp = (uint32_t *)((char *)sc->ring + PWMAUDIO_CB_BYTES);
	pwmaudio_ramp(ramp, PWMAUDIO_RAMP_FRAMES, sc->range, 0);
	for (i = 0; i < 2 * PWMAUDIO_RAMP_FRAMES; i++) {
		for (t = 0; t < 100 &&
		    (PWM_READ(sc, PWM_STA) & PWM_STA_FULL1) != 0; t++)
			DELAY(5);
		PWM_WRITE(sc, PWM_FIF1, ramp[i]);
	}
	for (t = 0; t < 100 && (PWM_READ(sc, PWM_STA) & PWM_STA_EMPT1) == 0;
	    t++)
		DELAY(5);
}

/* Stops both PWM channels and the DMA; the PWM clock keeps running. */
void
pwmaudio_hw_stop(struct pwmaudio_softc *sc)
{

	PWM_WRITE(sc, PWM_CTL, 0);
	DELAY(10);
	PWM_WRITE(sc, PWM_DMAC, PWM_DMAC_DEFAULT);
	dmaring_ch_stop(&sc->dma);
}

/*
 * Fills period 0 with a ramp from the idle output up to silence and the
 * other periods from the pcm buffer, sets both PWM channels to the range
 * of the rate with the FIFO shared, starts the DMA on block 0, then
 * enables the channels.  EBUSY when the PWM block is already running,
 * which is the case when the firmware plays through it.
 */
static int
pwmaudio_hw_start(struct pwmaudio_softc *sc)
{
	uint32_t *words;
	unsigned int i;

	PWMAUDIO_ASSERT(sc);
	if ((PWM_READ(sc, PWM_CTL) & (PWM_CTL_PWEN1 | PWM_CTL_PWEN2)) != 0)
		return (EBUSY);
	sc->ptr = sndbuf_getreadyptr(sc->buffer);
	words = (uint32_t *)((char *)sc->ring + PWMAUDIO_CB_BYTES);
	pwmaudio_ramp(words, PWMAUDIO_RAMP_FRAMES, sc->range, 1);
	pwmaudio_silence(words + 2 * PWMAUDIO_RAMP_FRAMES,
	    PWMAUDIO_PERIOD_WORDS - 2 * PWMAUDIO_RAMP_FRAMES, sc->range);
	for (i = 1; i < PWMAUDIO_PERIODS; i++)
		pwmaudio_fill(sc, i);
	sc->next_fill = 0;
	bus_dmamap_sync(sc->ring_tag, sc->ring_map, BUS_DMASYNC_PREWRITE);

	dmaring_ch_stop(&sc->dma);
	PWM_WRITE(sc, PWM_DMAC, PWM_DMAC_DEFAULT);
	DELAY(10);
	PWM_WRITE(sc, PWM_STA, PWM_STA_ERRORS);
	DELAY(10);
	PWM_WRITE(sc, PWM_RNG1, sc->range);
	DELAY(10);
	PWM_WRITE(sc, PWM_RNG2, sc->range);
	DELAY(10);
	PWM_WRITE(sc, PWM_CTL, PWM_CTL_CLRF);
	DELAY(10);
	PWM_WRITE(sc, PWM_DMAC, PWM_DMAC_ENAB | PWM_DMAC_DEFAULT);
	DELAY(10);
	dmaring_ch_start(&sc->dma, sc->cb_bus);
	PWM_WRITE(sc, PWM_CTL, PWM_CTL_PWEN1 | PWM_CTL_USEF1 |
	    PWM_CTL_PWEN2 | PWM_CTL_USEF2);

	sc->running = 1;
	sc->first_pass = 1;
	callout_reset(&sc->pump, pwmaudio_pump_ticks(sc), pwmaudio_pump, sc);
	return (0);
}

/*
 * The pump: refills every period the DMA has finished since the last pass
 * and tells pcm that the hardware pointer moved.
 */
static void
pwmaudio_pump(void *arg)
{
	struct pwmaudio_softc *sc;
	struct pcm_channel *ch;
	unsigned int k, n;
	int idx;

	sc = arg;
	n = 0;
	PWMAUDIO_LOCK(sc);
	if (!sc->running) {
		PWMAUDIO_UNLOCK(sc);
		return;
	}
	if ((DMA_READ(sc, DMA_CS) & DMA_CS_ERROR) != 0)
		sc->dma_errors++;
	if ((PWM_READ(sc, PWM_STA) & PWM_STA_GAPO12) != 0) {
		sc->gaps++;
		if (sc->first_pass)
			sc->gaps_first++;
		PWM_WRITE(sc, PWM_STA, PWM_STA_GAPO12);
	}
	sc->first_pass = 0;
	idx = dmaring_cb_index(DMA_READ(sc, DMA_CONBLK_AD), sc->cb_bus,
	    PWMAUDIO_PERIODS);
	if (idx < 0) {
		sc->bad_cb++;
	} else {
		n = dmaring_to_fill(idx, sc->next_fill, PWMAUDIO_PERIODS);
		if (n == PWMAUDIO_PERIODS - 1)
			sc->underruns++;
		for (k = 0; k < n; k++) {
			pwmaudio_fill(sc, sc->next_fill);
			sc->next_fill = (sc->next_fill + 1) % PWMAUDIO_PERIODS;
		}
		if (n > 0) {
			bus_dmamap_sync(sc->ring_tag, sc->ring_map,
			    BUS_DMASYNC_PREWRITE);
			sc->retrieved += n;
			sc->callbacks++;
		}
	}
	callout_reset(&sc->pump, pwmaudio_pump_ticks(sc), pwmaudio_pump, sc);
	ch = sc->channel;
	PWMAUDIO_UNLOCK(sc);
	if (n > 0)
		chn_intr(ch);
}

static void *
pwmchan_init(kobj_t obj, void *devinfo, struct snd_dbuf *b,
    struct pcm_channel *c, int dir)
{
	struct pwmaudio_softc *sc;
	void *buf;

	sc = devinfo;
	if (dir != PCMDIR_PLAY)
		return (NULL);
	buf = malloc(PWMAUDIO_BUFSZ, M_DEVBUF, M_WAITOK | M_ZERO);
	if (sndbuf_setup(b, buf, PWMAUDIO_BUFSZ) != 0 ||
	    sndbuf_resize(b, PWMAUDIO_BUFSZ / PWMAUDIO_BLKSZ,
	    PWMAUDIO_BLKSZ) != 0) {
		free(buf, M_DEVBUF);
		return (NULL);
	}
	PWMAUDIO_LOCK(sc);
	sc->channel = c;
	sc->buffer = b;
	PWMAUDIO_UNLOCK(sc);
	return (sc);
}

static int
pwmchan_free(kobj_t obj, void *data)
{
	struct pwmaudio_softc *sc;

	sc = data;
	free(sc->buffer->buf, M_DEVBUF);
	return (0);
}

static int
pwmchan_setformat(kobj_t obj, void *data, uint32_t format)
{

	return (format == pwmaudio_fmt[0] ? 0 : EINVAL);
}

static uint32_t
pwmchan_setspeed(kobj_t obj, void *data, uint32_t speed)
{
	struct pwmaudio_softc *sc;
	uint32_t range;

	sc = data;
	speed = MIN(MAX(speed, PWMAUDIO_RATE_MIN), PWMAUDIO_RATE_MAX);
	PWMAUDIO_LOCK(sc);
	range = pwmaudio_range(sc->clock_hz, speed);
	if (range != 0 && !sc->running) {
		sc->range = range;
		sc->rate = pwmaudio_rate(sc->clock_hz, range);
	}
	PWMAUDIO_UNLOCK(sc);
	/*
	 * The integer range leaves the real rate (dev.pcm.N.rate) within
	 * 0.02% of the asked one at 100 MHz; like a crystal's tolerance this
	 * is not reported, so programs that check the rate accept it.
	 */
	return (speed);
}

static uint32_t
pwmchan_setblocksize(kobj_t obj, void *data, uint32_t blocksize)
{

	return (PWMAUDIO_BLKSZ);
}

static int
pwmchan_trigger(kobj_t obj, void *data, int go)
{
	struct pwmaudio_softc *sc;
	int error;

	sc = data;
	error = 0;
	if (!PCMTRIG_COMMON(go))
		return (0);
	PWMAUDIO_LOCK(sc);
	switch (go) {
	case PCMTRIG_START:
		if (!sc->running)
			error = pwmaudio_hw_start(sc);
		break;
	case PCMTRIG_STOP:
	case PCMTRIG_ABORT:
		if (sc->running) {
			sc->running = 0;
			callout_stop(&sc->pump);
			pwmaudio_ramp_down(sc);
			pwmaudio_hw_stop(sc);
		}
		break;
	}
	PWMAUDIO_UNLOCK(sc);
	return (error);
}

static uint32_t
pwmchan_getptr(kobj_t obj, void *data)
{
	struct pwmaudio_softc *sc;
	uint32_t ptr;

	sc = data;
	PWMAUDIO_LOCK(sc);
	ptr = sc->ptr;
	PWMAUDIO_UNLOCK(sc);
	return (ptr);
}

static struct pcmchan_caps *
pwmchan_getcaps(kobj_t obj, void *data)
{

	return (&pwmaudio_caps);
}

static kobj_method_t pwmaudio_chan_methods[] = {
	KOBJMETHOD(channel_init,		pwmchan_init),
	KOBJMETHOD(channel_free,		pwmchan_free),
	KOBJMETHOD(channel_setformat,		pwmchan_setformat),
	KOBJMETHOD(channel_setspeed,		pwmchan_setspeed),
	KOBJMETHOD(channel_setblocksize,	pwmchan_setblocksize),
	KOBJMETHOD(channel_trigger,		pwmchan_trigger),
	KOBJMETHOD(channel_getptr,		pwmchan_getptr),
	KOBJMETHOD(channel_getcaps,		pwmchan_getcaps),
	KOBJMETHOD_END
};

DEFINE_CLASS(pwmaudio_chan, pwmaudio_chan_methods, sizeof(struct kobj));
