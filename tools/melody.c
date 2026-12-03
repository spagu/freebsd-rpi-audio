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
 * Plays a sine tone or a short tune on an OSS device (default /dev/dsp):
 *
 *   melody [-d device] tone [hz] [seconds]
 *   melody [-d device] tune
 *
 * Output is 16-bit little-endian, 2 channels, 48000 Hz.  Sample generation
 * is in melody-synth.c; this file only does the device I/O.
 *
 *   cc -Wall -Wextra -O2 -o melody melody.c melody-synth.c -lm
 */
#include <sys/ioctl.h>
#include <sys/soundcard.h>

#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#include "melody-synth.h"

#define CHUNK_FRAMES 1024
#define MAX_NOTE_BEATS 4

/* Writes all of buf, retrying short writes; returns 0 or -1. */
static int
writeAll(int fd, const void *buf, size_t len)
{
	const char *p = buf;

	while (len > 0) {
		ssize_t n = write(fd, p, len);

		if (n < 0) {
			perror("write");
			return -1;
		}
		p += n;
		len -= (size_t)n;
	}
	return 0;
}

/* Sets format, channels and rate; the device may answer with other values. */
static int
configure(int fd)
{
	int fmt = AFMT_S16_LE, ch = 2, rate = MELODY_RATE;

	if (ioctl(fd, SNDCTL_DSP_SETFMT, &fmt) < 0 ||
	    ioctl(fd, SNDCTL_DSP_CHANNELS, &ch) < 0 ||
	    ioctl(fd, SNDCTL_DSP_SPEED, &rate) < 0) {
		perror("ioctl");
		return -1;
	}
	printf("fmt=%#x ch=%d rate=%d\n", fmt, ch, rate);
	if (fmt != AFMT_S16_LE || ch != 2 || rate != MELODY_RATE) {
		fprintf(stderr, "melody: device did not accept S16_LE/2/%d\n",
		    MELODY_RATE);
		return -1;
	}
	return 0;
}

static int
playTone(int fd, const struct melodyOptions *opt)
{
	int16_t buf[2 * CHUNK_FRAMES];
	size_t total = (size_t)(opt->seconds * MELODY_RATE), done = 0;
	double phase = 0.0;

	while (done < total) {
		size_t n = total - done < CHUNK_FRAMES ? total - done : CHUNK_FRAMES;

		fillSine(buf, n, opt->hz, MELODY_TONE_AMPLITUDE, &phase, n);
		if (writeAll(fd, buf, n * 2 * sizeof(int16_t)) != 0)
			return -1;
		done += n;
	}
	return 0;
}

static int
playTune(int fd)
{
	static int16_t buf[2 * MAX_NOTE_BEATS * 14400];
	size_t i;

	for (i = 0; i < tuneLength(); i++) {
		const struct melodyNote *note = tuneNote(i);
		size_t frames = (size_t)note->beats * beatFrames();
		double phase = 0.0;

		if (note->isRest)
			fillSilence(buf, frames);
		else
			fillSine(buf, frames, noteFrequency(note->semitones),
			    MELODY_TUNE_AMPLITUDE, &phase, frames * 85 / 100);
		if (writeAll(fd, buf, frames * 2 * sizeof(int16_t)) != 0)
			return -1;
	}
	return 0;
}

int
main(int argc, char **argv)
{
	struct melodyOptions opt;
	const char *err;
	int fd, rc;

	if (parseArgs(argc, argv, &opt, &err) != 0) {
		fprintf(stderr, "melody: %s\n"
		    "usage: melody [-d device] tone [hz] [seconds] | tune\n", err);
		return 64;
	}
	fd = open(opt.device, O_WRONLY);
	if (fd < 0) {
		perror(opt.device);
		return 1;
	}
	rc = configure(fd);
	if (rc == 0)
		rc = opt.mode == MELODY_TUNE ? playTune(fd) : playTone(fd, &opt);
	if (close(fd) < 0)
		rc = -1;
	return rc == 0 ? 0 : 1;
}
