/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/* Pure part of melody; see melody-synth.h. */
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "melody-synth.h"

#define TWO_PI 6.283185307179586476925286766559

/* A short original tune: a rising figure, a turn, and a falling answer. */
static const struct melodyNote tune[] = {
	{ -9, 1, 0 }, { -5, 1, 0 }, { -2, 1, 0 }, { 3, 2, 0 }, { 0, 1, 0 },
	{ -2, 1, 0 }, { -5, 2, 0 }, { 0, 1, 1 },
	{ -4, 1, 0 }, { 0, 1, 0 }, { 3, 1, 0 }, { 7, 2, 0 }, { 5, 1, 0 },
	{ 3, 1, 0 }, { 0, 1, 0 }, { -9, 3, 0 }, { 0, 1, 1 },
};

/* 0.3 s per beat at the sample rate. */
#define BEAT_FRAMES ((size_t)(MELODY_RATE * 3 / 10))

double
noteFrequency(int semitones)
{
	return 440.0 * pow(2.0, semitones / 12.0);
}

void
fillSine(int16_t *out, size_t frames, double hz, double amp, double *phase,
    size_t fadeFrom)
{
	double step = TWO_PI * hz / MELODY_RATE;
	double p = *phase;
	size_t i;

	for (i = 0; i < frames; i++) {
		double env = 1.0;
		int16_t v;

		if (i >= fadeFrom)
			env = (double)(frames - i) / (double)(frames - fadeFrom);
		v = (int16_t)(amp * env * sin(p));
		out[2 * i] = out[2 * i + 1] = v;
		p += step;
	}
	*phase = fmod(p, TWO_PI);
}

void
fillSilence(int16_t *out, size_t frames)
{
	memset(out, 0, frames * 2 * sizeof(int16_t));
}

size_t
tuneLength(void)
{
	return sizeof(tune) / sizeof(tune[0]);
}

const struct melodyNote *
tuneNote(size_t i)
{
	return i < tuneLength() ? &tune[i] : NULL;
}

size_t
beatFrames(void)
{
	return BEAT_FRAMES;
}

/* Parses a number in [min, max] (NaN fails); returns 0 when it is one. */
static int
parseNumber(const char *s, double min, double max, double *val)
{
	char *end;
	double d;

	errno = 0;
	d = strtod(s, &end);
	if (end == s || *end != '\0' || errno != 0 || !(d >= min) || !(d <= max))
		return -1;
	*val = d;
	return 0;
}

int
parseArgs(int argc, char **argv, struct melodyOptions *opt, const char **err)
{
	int i = 1;

	opt->mode = MELODY_TONE;
	opt->device = MELODY_DEFAULT_DEVICE;
	opt->hz = MELODY_DEFAULT_HZ;
	opt->seconds = MELODY_DEFAULT_SECONDS;

	if (argc > 1 && strcmp(argv[1], "-d") == 0) {
		if (argc < 3) {
			*err = "option -d needs a device";
			return 1;
		}
		opt->device = argv[2];
		i = 3;
	}
	if (i >= argc) {
		*err = "missing mode (tone or tune)";
		return 1;
	}
	if (strcmp(argv[i], "tune") == 0) {
		opt->mode = MELODY_TUNE;
		if (i + 1 != argc) {
			*err = "tune takes no arguments";
			return 1;
		}
		return 0;
	}
	if (strcmp(argv[i], "tone") != 0) {
		*err = "unknown mode (use tone or tune)";
		return 1;
	}
	if (argc - i > 3) {
		*err = "too many arguments";
		return 1;
	}
	if (argc - i > 1 &&
	    parseNumber(argv[i + 1], 20.0, 20000.0, &opt->hz) != 0) {
		*err = "frequency must be 20 to 20000 Hz";
		return 1;
	}
	if (argc - i > 2 &&
	    parseNumber(argv[i + 2], 0.1, MELODY_MAX_SECONDS, &opt->seconds) != 0) {
		*err = "seconds must be 0.1 to 600";
		return 1;
	}
	return 0;
}
