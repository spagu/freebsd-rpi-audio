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
 * Kernel-independent helpers of bcm2835_pwmaudio; see pwmaudio_calc.h.
 * No kernel or libc calls, so the same file builds in the module and in
 * the host test.
 */

#include "pwmaudio_calc.h"

/*
 * PWM range (clock cycles per sample of one channel) for a sample rate:
 * clock_hz / rate rounded to the nearest integer.  Both channels share the
 * FIFO in lock step with the same range (9.6, FIF1), so one frame takes
 * range cycles per channel.  Returns 0 when the rate is 0 or the range
 * would be below PWMAUDIO_RANGE_MIN.
 */
uint32_t
pwmaudio_range(uint32_t clock_hz, uint32_t rate)
{
	uint32_t range;

	if (rate == 0)
		return (0);
	range = (uint32_t)(((uint64_t)clock_hz + rate / 2) / rate);
	if (range < PWMAUDIO_RANGE_MIN)
		return (0);
	return (range);
}

/* Sample rate a range gives, rounded to the nearest Hz; 0 for range 0. */
uint32_t
pwmaudio_rate(uint32_t clock_hz, uint32_t range)
{

	if (range == 0)
		return (0);
	return ((uint32_t)(((uint64_t)clock_hz + range / 2) / range));
}

/*
 * FIFO word for a signed 16-bit sample: the number of high cycles out of
 * range (PWM mode, MSEN 0).  -32768 gives 0, 0 gives range / 2, 32767
 * gives range - 1.
 */
uint32_t
pwmaudio_word(int16_t sample, uint32_t range)
{

	return ((uint32_t)(((uint64_t)((int32_t)sample + 32768) * range) >>
	    16));
}

/*
 * A sample scaled by a mixer level from 0 (mute) to PWMAUDIO_LEVEL_MAX
 * (unchanged), linear like the levels of mixer(8).  Levels above the
 * maximum count as the maximum.
 */
int16_t
pwmaudio_scale(int16_t sample, unsigned int level)
{

	if (level >= PWMAUDIO_LEVEL_MAX)
		return (sample);
	return ((int16_t)((int32_t)sample * (int32_t)level /
	    PWMAUDIO_LEVEL_MAX));
}

/*
 * Converts n interleaved stereo samples (left first) into n FIFO words,
 * the left ones scaled by level left and the right ones by level right.
 */
void
pwmaudio_convert(uint32_t *dst, const int16_t *src, size_t n, uint32_t range,
    unsigned int left, unsigned int right)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = pwmaudio_word(pwmaudio_scale(src[i],
		    (i & 1) == 0 ? left : right), range);
}

/* Fills n FIFO words with the word of sample 0. */
void
pwmaudio_silence(uint32_t *dst, size_t n, uint32_t range)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = pwmaudio_word(0, range);
}

/*
 * A ramp between the idle output (word 0, what the pins show while the
 * channels are off) and silence (range / 2) over frames stereo frames, two
 * words each.  up != 0 rises to range / 2 in the last frame; up == 0
 * starts one step below range / 2 and ends at 0.  Played before a stream
 * starts and after it ends, it replaces the step that clicks.
 */
void
pwmaudio_ramp(uint32_t *dst, size_t frames, uint32_t range, int up)
{
	uint64_t half;
	size_t i, k;

	half = range / 2;
	for (i = 0; i < frames; i++) {
		k = up ? i + 1 : frames - 1 - i;
		dst[2 * i] = dst[2 * i + 1] = (uint32_t)(half * k / frames);
	}
}
