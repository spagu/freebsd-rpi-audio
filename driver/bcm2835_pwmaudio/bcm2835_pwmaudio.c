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
 * bcm2835_pwmaudio: pcm(4) playback on the 3.5 mm jack of the Raspberry
 * Pi 3 Model B through the PWM block in FIFO mode fed by DMA, without the
 * VideoCore firmware.  Attaches to the device tree node of the PWM block
 * ("brcm,bcm2835-pwm"), which the board's firmware leaves disabled; the
 * jack pins are GPIO 40 and 41 in ALT0 (docs/pwm-audio.md).
 *
 * Uses from the kernel: bcm2835_clkman for the PWM clock, bcm_dma for a
 * DMA channel (allocated there, its registers mapped and driven here with
 * a ring of control blocks), bcm283x_armc_to_vcbus for bus addresses.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>

#include <machine/bus.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>

#include <dev/sound/pcm/sound.h>

#include <arm/broadcom/bcm2835/bcm2835_clkman.h>
#include <arm/broadcom/bcm2835/bcm2835_dma.h>
#include <arm/broadcom/bcm2835/bcm2835_vcbus.h>

#include "bcm_dmaring.h"
#include "pwmaudio_calc.h"
#include "pwmaudio_var.h"

static struct ofw_compat_data compat_data[] = {
	{ "brcm,bcm2835-pwm",	1 },
	{ NULL,			0 }
};

/* Boards whose jack pins are documented in docs/pwm-audio.md. */
static const char *board_compat[] = {
	"raspberrypi,2-model-b",
	"raspberrypi,3-model-b",
	NULL
};

/* Set once the "board not in the list" line is printed; per module load. */
static int pwmaudio_board_said;

static int
pwmaudio_board_ok(device_t dev)
{
	char model[64];
	phandle_t root;
	int i;

	root = OF_finddevice("/");
	for (i = 0; board_compat[i] != NULL; i++)
		if (ofw_bus_node_is_compatible(root, board_compat[i]))
			return (1);
	/* Probe runs again whenever a driver is added; say it once. */
	if (!pwmaudio_board_said) {
		pwmaudio_board_said = 1;
		if (OF_getprop(root, "compatible", model, sizeof(model)) <= 0)
			strlcpy(model, "unknown", sizeof(model));
		model[sizeof(model) - 1] = '\0';
		/* Not device_printf: the unit name is "pcm" while probing. */
		printf("bcm2835_pwmaudio: board %s is not one whose jack pins "
		    "are known, not attaching to node %s\n", model,
		    ofw_bus_get_name(dev));
	}
	return (0);
}

/*
 * The node's status is not checked: the firmware sets it "disabled" and
 * nothing else drives the block then.  BUS_PROBE_LOW_PRIORITY lets
 * bcm283x_pwm win when the node is enabled and that module is loaded.
 */
static int
pwmaudio_probe(device_t dev)
{

	if (ofw_bus_search_compatible(dev, compat_data)->ocd_data == 0)
		return (ENXIO);
	if (!pwmaudio_board_ok(dev))
		return (ENXIO);
	device_set_desc(dev, "BCM2835 PWM audio");
	return (BUS_PROBE_LOW_PRIORITY);
}

static void
pwmaudio_ring_cb(void *arg, bus_dma_segment_t *segs, int nseg, int error)
{
	bus_addr_t *pa;

	pa = arg;
	if (error == 0 && nseg == 1)
		*pa = segs[0].ds_addr;
}

/* One coherent block below the VideoCore limit: control blocks, periods. */
static int
pwmaudio_ring_alloc(struct pwmaudio_softc *sc)
{
	bus_addr_t pa;
	int error;

	error = bus_dma_tag_create(bus_get_dma_tag(sc->dev), 32, 0,
	    bcm283x_dmabus_peripheral_lowaddr(), BUS_SPACE_MAXADDR, NULL, NULL,
	    PWMAUDIO_RING_BYTES, 1, PWMAUDIO_RING_BYTES, 0, NULL, NULL,
	    &sc->ring_tag);
	if (error != 0)
		return (error);
	error = bus_dmamem_alloc(sc->ring_tag, &sc->ring,
	    BUS_DMA_WAITOK | BUS_DMA_COHERENT | BUS_DMA_ZERO, &sc->ring_map);
	if (error != 0)
		return (error);
	pa = 0;
	error = bus_dmamap_load(sc->ring_tag, sc->ring_map, sc->ring,
	    PWMAUDIO_RING_BYTES, pwmaudio_ring_cb, &pa, BUS_DMA_NOWAIT);
	if (error != 0 || pa == 0)
		return (error != 0 ? error : ENOMEM);
	sc->ring_loaded = 1;
	sc->cb_bus = (uint32_t)ARMC_TO_VCBUS(pa);
	sc->data_bus = (uint32_t)ARMC_TO_VCBUS(pa + PWMAUDIO_CB_BYTES);
	dmaring_chain(sc->ring, PWMAUDIO_PERIODS, sc->cb_bus, sc->data_bus,
	    PWMAUDIO_PERIOD_BYTES, sc->fifo_bus, PWMAUDIO_DREQ_PWM);
	pwmaudio_silence((uint32_t *)((char *)sc->ring + PWMAUDIO_CB_BYTES),
	    PWMAUDIO_PERIODS * PWMAUDIO_PERIOD_WORDS, sc->range);
	bus_dmamap_sync(sc->ring_tag, sc->ring_map, BUS_DMASYNC_PREWRITE);
	return (0);
}

/*
 * Remembers the PWM clock and registers before attach changes them.  The
 * firmware turns on the PWM clock and block for its own jack output and
 * fails that output (EAGAIN in bcm2835_audio) when it later finds the
 * clock stopped, so detach puts back what was here.
 */
static void
pwmaudio_save(struct pwmaudio_softc *sc)
{
	struct pwmaudio_saved *s;

	s = &sc->saved;
	s->cm_ctl = bcm_cm_read(&sc->cm, CM_PWMCTL);
	s->cm_div = bcm_cm_read(&sc->cm, CM_PWMCTL + 4);
	s->ctl = PWM_READ(sc, PWM_CTL);
	s->dmac = PWM_READ(sc, PWM_DMAC);
	s->rng1 = PWM_READ(sc, PWM_RNG1);
	s->rng2 = PWM_READ(sc, PWM_RNG2);
	s->valid = 1;
	device_printf(sc->dev, "at attach: CM_PWMCTL 0x%08x CM_PWMDIV 0x%08x "
	    "CTL 0x%08x STA 0x%08x DMAC 0x%08x RNG1 %u RNG2 %u\n", s->cm_ctl,
	    s->cm_div, s->ctl, PWM_READ(sc, PWM_STA), s->dmac, s->rng1,
	    s->rng2);
}

/* Puts back what pwmaudio_save() found; the block is stopped. */
static void
pwmaudio_restore(struct pwmaudio_softc *sc)
{
	struct pwmaudio_saved *s;
	int error;

	s = &sc->saved;
	PWM_WRITE(sc, PWM_RNG1, s->rng1);
	PWM_WRITE(sc, PWM_RNG2, s->rng2);
	PWM_WRITE(sc, PWM_DMAC, s->dmac);
	error = bcm_cm_set(&sc->cm, CM_PWMCTL, s->cm_ctl, s->cm_div);
	PWM_WRITE(sc, PWM_CTL, s->ctl);
	device_printf(sc->dev, "at detach: CM_PWMCTL 0x%08x CM_PWMDIV "
	    "0x%08x%s\n", bcm_cm_read(&sc->cm, CM_PWMCTL),
	    bcm_cm_read(&sc->cm, CM_PWMCTL + 4),
	    error != 0 ? ", clock did not settle" : "");
}

/* Releases whatever attach got; safe on a partly attached softc. */
static void
pwmaudio_release(struct pwmaudio_softc *sc)
{

	if (sc->dma.mapped)
		pwmaudio_hw_stop(sc);
	dmaring_ch_free(&sc->dma);
	if (sc->saved.valid)
		pwmaudio_restore(sc);
	bcm_cm_unmap(&sc->cm);
	if (sc->ring_loaded)
		bus_dmamap_unload(sc->ring_tag, sc->ring_map);
	if (sc->ring != NULL)
		bus_dmamem_free(sc->ring_tag, sc->ring, sc->ring_map);
	if (sc->ring_tag != NULL)
		bus_dma_tag_destroy(sc->ring_tag);
	if (sc->mem != NULL)
		bus_release_resource(sc->dev, SYS_RES_MEMORY, 0, sc->mem);
	mtx_destroy(&sc->lock);
	free(sc, M_DEVBUF);
}

/* Reads CM_PWMCTL (arg2 0) or CM_PWMDIV (arg2 4). */
static int
pwmaudio_cm_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct pwmaudio_softc *sc;
	uint32_t v;

	sc = arg1;
	v = bcm_cm_read(&sc->cm, CM_PWMCTL + arg2);
	return (sysctl_handle_32(oidp, &v, 0, req));
}

/* Reads a PWM (arg2 < DMA_CH_SIZE) or DMA (arg2 - DMA_CH_SIZE) register. */
static int
pwmaudio_reg_sysctl(SYSCTL_HANDLER_ARGS)
{
	struct pwmaudio_softc *sc;
	uint32_t v;

	sc = arg1;
	PWMAUDIO_LOCK(sc);
	if (arg2 < DMA_CH_SIZE)
		v = PWM_READ(sc, arg2);
	else
		v = DMA_READ(sc, arg2 - DMA_CH_SIZE);
	PWMAUDIO_UNLOCK(sc);
	return (sysctl_handle_32(oidp, &v, 0, req));
}

static void
pwmaudio_sysctl_init(struct pwmaudio_softc *sc)
{
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid_list *t;

	ctx = device_get_sysctl_ctx(sc->dev);
	t = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_U32(ctx, t, OID_AUTO, "clock", CTLFLAG_RD, &sc->clock_hz,
	    0, "PWM clock set by bcm2835_clkman (Hz)");
	SYSCTL_ADD_U32(ctx, t, OID_AUTO, "range", CTLFLAG_RD, &sc->range, 0,
	    "PWM range (clock cycles per sample)");
	SYSCTL_ADD_U32(ctx, t, OID_AUTO, "rate", CTLFLAG_RD, &sc->rate, 0,
	    "Sample rate clock / range (Hz)");
	SYSCTL_ADD_INT(ctx, t, OID_AUTO, "dma_channel", CTLFLAG_RD,
	    &sc->dma.ch, 0, "DMA channel from bcm_dma");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "callbacks", CTLFLAG_RD,
	    &sc->callbacks, 0, "Pump passes that refilled periods");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "submitted", CTLFLAG_RD,
	    &sc->submitted, 0, "Periods written to the DMA ring");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "retrieved", CTLFLAG_RD,
	    &sc->retrieved, 0, "Periods the DMA finished");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "underruns", CTLFLAG_RD,
	    &sc->underruns, 0, "Pump passes with only the playing period left");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "bad_cb", CTLFLAG_RD, &sc->bad_cb,
	    0, "Pump passes with the DMA outside the ring");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "dma_errors", CTLFLAG_RD,
	    &sc->dma_errors, 0, "Pump passes with the DMA ERROR bit set");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "gaps", CTLFLAG_RD, &sc->gaps, 0,
	    "Pump passes that found a PWM FIFO gap (GAPO1 or GAPO2)");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "gaps_first", CTLFLAG_RD,
	    &sc->gaps_first, 0, "Of gaps, those in the first pass of a stream");
	SYSCTL_ADD_U64(ctx, t, OID_AUTO, "gaps_stop", CTLFLAG_RD,
	    &sc->gaps_stop, 0, "Stream stops that found a PWM FIFO gap");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "cm_ctl",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    pwmaudio_cm_sysctl, "IU", "Clock manager CM_PWMCTL register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "cm_div",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 4,
	    pwmaudio_cm_sysctl, "IU", "Clock manager CM_PWMDIV register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "pwm_ctl",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, PWM_CTL,
	    pwmaudio_reg_sysctl, "IU", "PWM CTL register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "pwm_sta",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, PWM_STA,
	    pwmaudio_reg_sysctl, "IU", "PWM STA register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "dma_cs",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc,
	    DMA_CH_SIZE + DMA_CS, pwmaudio_reg_sysctl, "IU",
	    "DMA channel CS register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "dma_conblk",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc,
	    DMA_CH_SIZE + DMA_CONBLK_AD, pwmaudio_reg_sysctl, "IU",
	    "DMA channel CONBLK_AD register");
	SYSCTL_ADD_PROC(ctx, t, OID_AUTO, "dma_debug",
	    CTLTYPE_U32 | CTLFLAG_RD | CTLFLAG_MPSAFE, sc,
	    DMA_CH_SIZE + DMA_DEBUG, pwmaudio_reg_sysctl, "IU",
	    "DMA channel DEBUG register");
}

static int
pwmaudio_attach(device_t dev)
{
	struct pwmaudio_softc *sc;
	char status[SND_STATUSLEN];
	uint32_t ctl;
	int error, rid;

	sc = malloc(sizeof(*sc), M_DEVBUF, M_WAITOK | M_ZERO);
	sc->dev = dev;
	sc->dma.ch = BCM_DMA_CH_INVALID;
	mtx_init(&sc->lock, device_get_nameunit(dev), "bcm2835_pwmaudio",
	    MTX_DEF);
	callout_init(&sc->pump, 1);

	rid = 0;
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid,
	    RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot map the PWM registers\n");
		error = ENXIO;
		goto fail;
	}
	if (bcm_cm_map(dev, &sc->cm) != 0 || !bcm_cm_has(&sc->cm, CM_PWMCTL)) {
		device_printf(dev, "no clock manager window\n");
		error = ENXIO;
		goto fail;
	}
	ctl = PWM_READ(sc, PWM_CTL);
	if ((ctl & (PWM_CTL_PWEN1 | PWM_CTL_PWEN2)) != 0) {
		device_printf(dev, "at attach: CTL 0x%08x\n", ctl);
		device_printf(dev, "PWM block in use, not attaching\n");
		error = EBUSY;
		goto fail;
	}
	sc->fifo_bus = (uint32_t)ARMC_TO_VCBUS(rman_get_start(sc->mem) +
	    PWM_FIF1);

	pwmaudio_save(sc);

	sc->clkman = devclass_get_device(devclass_find("bcm2835_clkman"), 0);
	if (sc->clkman == NULL) {
		device_printf(dev, "no bcm2835_clkman\n");
		error = ENXIO;
		goto fail;
	}
	sc->clock_hz = bcm2835_clkman_set_frequency(sc->clkman,
	    BCM_PWM_CLKSRC, PWMAUDIO_CLOCK_HZ);
	sc->range = pwmaudio_range(sc->clock_hz, PWMAUDIO_RATE_DEFAULT);
	if (sc->range == 0) {
		device_printf(dev, "PWM clock %u Hz unusable\n", sc->clock_hz);
		error = ENXIO;
		goto fail;
	}
	sc->rate = pwmaudio_rate(sc->clock_hz, sc->range);

	error = dmaring_ch_alloc(&sc->dma, rman_get_bustag(sc->mem), dev);
	if (error != 0) {
		device_printf(dev, "no DMA channel (%d)\n", error);
		goto fail;
	}
	if ((error = pwmaudio_ring_alloc(sc)) != 0) {
		device_printf(dev, "no DMA ring (%d)\n", error);
		goto fail;
	}

	sc->level_left = sc->level_right = PWMAUDIO_LEVEL_MAX;
	pcm_init(dev, sc);
	if (pwmaudio_mixer_attach(sc) != 0)
		device_printf(dev, "no mixer, volume stays at full scale\n");
	pcm_addchan(dev, PCMDIR_PLAY, &pwmaudio_chan_class, sc);
	snprintf(status, sizeof(status), "at mem 0x%jx dma %d",
	    (uintmax_t)rman_get_start(sc->mem), sc->dma.ch);
	if ((error = pcm_register(dev, status)) != 0) {
		device_printf(dev, "pcm_register failed (%d)\n", error);
		goto fail;
	}
	pwmaudio_sysctl_init(sc);
	device_printf(dev, "PWM clock %u Hz, range %u, %u Hz, DMA channel "
	    "%d\n", sc->clock_hz, sc->range, sc->rate, sc->dma.ch);
	return (0);

fail:
	pwmaudio_release(sc);
	return (error);
}

static int
pwmaudio_detach(device_t dev)
{
	struct pwmaudio_softc *sc;
	int error;

	sc = pcm_getdevinfo(dev);
	if ((error = pcm_unregister(dev)) != 0)
		return (error);
	PWMAUDIO_LOCK(sc);
	sc->running = 0;
	PWMAUDIO_UNLOCK(sc);
	callout_drain(&sc->pump);
	pwmaudio_release(sc);
	return (0);
}

static device_method_t pwmaudio_methods[] = {
	DEVMETHOD(device_probe,		pwmaudio_probe),
	DEVMETHOD(device_attach,	pwmaudio_attach),
	DEVMETHOD(device_detach,	pwmaudio_detach),
	DEVMETHOD_END
};

static driver_t pwmaudio_driver = {
	"pcm",
	pwmaudio_methods,
	PCM_SOFTC_SIZE,
};

DRIVER_MODULE(bcm2835_pwmaudio, simplebus, pwmaudio_driver, 0, 0);
MODULE_DEPEND(bcm2835_pwmaudio, sound, SOUND_MINVER, SOUND_PREFVER,
    SOUND_MAXVER);
/*
 * In arm64 GENERIC the clock manager is part of the kernel; armv7 GENERIC
 * has it only as bcm283x_clkman.ko, whose symbols a module sees only
 * through a dependency.
 */
MODULE_DEPEND(bcm2835_pwmaudio, bcm2835_clkman, 1, 1, 1);
MODULE_VERSION(bcm2835_pwmaudio, 1);
