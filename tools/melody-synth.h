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
 * Pure part of melody: note frequencies, sample generation and argument
 * parsing.  No I/O, so it is tested on the host (tests/melody-test.c).
 */
#ifndef MELODY_SYNTH_H
#define MELODY_SYNTH_H

#include <stddef.h>
#include <stdint.h>

#define MELODY_RATE 48000
#define MELODY_DEFAULT_DEVICE "/dev/dsp"
#define MELODY_DEFAULT_HZ 440.0
#define MELODY_DEFAULT_SECONDS 5.0
#define MELODY_MAX_SECONDS 600.0
#define MELODY_TONE_AMPLITUDE 12000.0
#define MELODY_TUNE_AMPLITUDE 28000.0

enum melodyMode { MELODY_TONE, MELODY_TUNE };

struct melodyOptions {
	enum melodyMode mode;
	const char *device;
	double hz;
	double seconds;
};

/* One note of the tune: semitones from A4 (ignored for a rest), length in beats. */
struct melodyNote {
	int semitones;
	int beats;
	int isRest;
};

/* Frequency in Hz of the note that is semitones away from A4 (440 Hz). */
double noteFrequency(int semitones);

/*
 * Writes frames stereo frames of a sine wave of frequency hz and peak
 * amplitude amp into out.  *phase (radians) is where the wave starts and is
 * updated to where it ends, so consecutive calls join without a click.
 * Frames from index fadeFrom on fall linearly to zero at the end of the
 * buffer; pass fadeFrom >= frames for no fade.
 */
void fillSine(int16_t *out, size_t frames, double hz, double amp,
    double *phase, size_t fadeFrom);

/* Fills frames stereo frames with silence. */
void fillSilence(int16_t *out, size_t frames);

/* Number of notes of the built-in tune, and note i of it (NULL if out of range). */
size_t tuneLength(void);
const struct melodyNote *tuneNote(size_t i);

/* Frames of one beat of the tune. */
size_t beatFrames(void);

/*
 * Parses the command line:
 *   melody [-d device] tone [hz] [seconds]
 *   melody [-d device] tune
 * Returns 0 on success; otherwise a message is stored in *err and the
 * result is non-zero.
 */
int parseArgs(int argc, char **argv, struct melodyOptions *opt,
    const char **err);

#endif /* MELODY_SYNTH_H */
