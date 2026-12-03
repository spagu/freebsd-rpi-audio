/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/* Synthesis tests of tests/melody-test.c: frequency, sine, fade, tune. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../tools/melody-synth.h"
#include "melody-test.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

void
testFrequency(void)
{
	check("a4 is 440", near(noteFrequency(0), 440.0, 1e-9));
	check("octave up doubles", near(noteFrequency(12), 880.0, 1e-9));
	check("octave down halves", near(noteFrequency(-12), 220.0, 1e-9));
	check("c4 is 261.63", near(noteFrequency(-9), 261.6256, 1e-3));
}

void
testFillSine(void)
{
	static int16_t buf[2 * 480];
	double phase = 0.0;
	size_t i;
	int same = 1, inRange = 1, peak = 0;

	fillSine(buf, 480, 100.0, 10000.0, &phase, 480);
	for (i = 0; i < 480; i++) {
		if (buf[2 * i] != buf[2 * i + 1])
			same = 0;
		if (buf[2 * i] > 10000 || buf[2 * i] < -10000)
			inRange = 0;
		if (buf[2 * i] > peak)
			peak = buf[2 * i];
	}
	check("fillSine: channels equal", same);
	check("fillSine: within amplitude", inRange);
	check("fillSine: reaches amplitude", peak > 9900);
	check("fillSine: starts at zero", buf[0] == 0);
	/* 480 frames of 100 Hz at 48 kHz is exactly one period. */
	check("fillSine: full period returns phase to 0",
	    near(phase, 0.0, 1e-6) || near(phase, 2 * M_PI, 1e-6));
}

void
testPhaseContinuation(void)
{
	static int16_t whole[2 * 200], first[2 * 100], second[2 * 100];
	double p = 0.0, q = 0.0;
	int same = 1;
	size_t i;

	fillSine(whole, 200, 440.0, 12000.0, &p, 200);
	fillSine(first, 100, 440.0, 12000.0, &q, 100);
	fillSine(second, 100, 440.0, 12000.0, &q, 100);
	for (i = 0; i < 100; i++)
		if (first[2 * i] != whole[2 * i] ||
		    second[2 * i] != whole[2 * (i + 100)])
			same = 0;
	check("fillSine: two calls equal one call", same);
	check("fillSine: phase stays below 2 pi", q >= 0.0 && q < 2 * M_PI);
}

void
testFade(void)
{
	static int16_t buf[2 * 1000];
	double phase = M_PI / 2;	/* hz 0: constant 1 times the envelope */

	fillSine(buf, 1000, 0.0, 20000.0, &phase, 500);
	check("fade: before fadeFrom full", buf[499 * 2] > 19000);
	check("fade: last frame near zero", buf[999 * 2] >= 0 && buf[999 * 2] < 100);
	check("fade: halfway about half", buf[750 * 2] > 8000 && buf[750 * 2] < 12000);
}

void
testSilence(void)
{
	static int16_t buf[2 * 64];
	size_t i;
	int zero = 1;

	memset(buf, 0x55, sizeof(buf));
	fillSilence(buf, 64);
	for (i = 0; i < 128; i++)
		if (buf[i] != 0)
			zero = 0;
	check("fillSilence: all zero", zero);
}

void
testTune(void)
{
	size_t i, rests = 0;
	int ok = 1;

	check("tune: has notes", tuneLength() > 8);
	check("tune: out of range is NULL", tuneNote(tuneLength()) == NULL);
	for (i = 0; i < tuneLength(); i++) {
		const struct melodyNote *n = tuneNote(i);

		if (n == NULL || n->beats < 1 || n->beats > 4)
			ok = 0;
		else if (n->isRest)
			rests++;
		else if (noteFrequency(n->semitones) < 100 ||
		    noteFrequency(n->semitones) > 2000)
			ok = 0;
	}
	check("tune: notes sane", ok);
	check("tune: has rests", rests > 0);
	check("beatFrames: 0.3 s", beatFrames() == MELODY_RATE * 3 / 10);
}
