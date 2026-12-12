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
 * Mixer of bcm2835_pwmaudio: one control, "vol", for each side.  The PWM
 * block has no gain of its own, so the levels are kept in the softc and
 * pwmaudio_convert() scales the samples with them as it fills the DMA
 * periods; a change is heard after the periods already filled, at most
 * PWMAUDIO_PERIODS - 1 periods (32 ms at 48 kHz).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/lock.h>
#include <sys/mutex.h>

#include <machine/bus.h>

#include <dev/sound/pcm/sound.h>

#include "bcm_dmaring.h"
#include "pwmaudio_calc.h"
#include "pwmaudio_var.h"

#include "mixer_if.h"

static int
pwmmix_init(struct snd_mixer *m)
{

	mix_setdevs(m, SOUND_MASK_VOLUME);
	return (0);
}

static int
pwmmix_set(struct snd_mixer *m, unsigned dev, unsigned left, unsigned right)
{
	struct pwmaudio_softc *sc;

	sc = mix_getdevinfo(m);
	if (dev != SOUND_MIXER_VOLUME)
		return (-1);
	PWMAUDIO_LOCK(sc);
	sc->level_left = left;
	sc->level_right = right;
	PWMAUDIO_UNLOCK(sc);
	return (left | (right << 8));
}

static kobj_method_t pwmaudio_mixer_methods[] = {
	KOBJMETHOD(mixer_init,	pwmmix_init),
	KOBJMETHOD(mixer_set,	pwmmix_set),
	KOBJMETHOD_END
};

MIXER_DECLARE(pwmaudio_mixer);

/* Adds the mixer to the pcm device; call between pcm_init() and pcm_register(). */
int
pwmaudio_mixer_attach(struct pwmaudio_softc *sc)
{

	return (mixer_init(sc->dev, &pwmaudio_mixer_class, sc));
}
