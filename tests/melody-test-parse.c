/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/* Argument parser tests of tests/melody-test.c. */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "../tools/melody-synth.h"
#include "melody-test.h"

/* Runs parseArgs on a argc strings; returns its result. */
static int
parse(struct melodyOptions *o, const char **err, int argc, ...)
{
	char *argv[8];
	va_list ap;
	int i;

	va_start(ap, argc);
	for (i = 0; i < argc; i++)
		argv[i] = va_arg(ap, char *);
	va_end(ap);
	*err = NULL;
	return parseArgs(argc, argv, o, err);
}

void
testParseOk(void)
{
	struct melodyOptions o;
	const char *err;

	check("parse: tone defaults", parse(&o, &err, 2, "melody", "tone") == 0 &&
	    o.mode == MELODY_TONE && near(o.hz, 440, 1e-9) &&
	    near(o.seconds, 5, 1e-9) && strcmp(o.device, "/dev/dsp") == 0);
	check("parse: tone hz", parse(&o, &err, 3, "melody", "tone", "1000") == 0 &&
	    near(o.hz, 1000, 1e-9));
	check("parse: tone hz seconds",
	    parse(&o, &err, 4, "melody", "tone", "523.25", "0.5") == 0 &&
	    near(o.hz, 523.25, 1e-9) && near(o.seconds, 0.5, 1e-9));
	check("parse: tune", parse(&o, &err, 2, "melody", "tune") == 0 &&
	    o.mode == MELODY_TUNE);
	check("parse: -d tune", parse(&o, &err, 4, "melody", "-d", "/dev/dsp1", "tune") == 0 &&
	    o.mode == MELODY_TUNE && strcmp(o.device, "/dev/dsp1") == 0);
	check("parse: -d tone hz",
	    parse(&o, &err, 5, "melody", "-d", "/dev/x", "tone", "300") == 0 &&
	    strcmp(o.device, "/dev/x") == 0 && near(o.hz, 300, 1e-9));
}

void
testParseBad(void)
{
	struct melodyOptions o;
	const char *err;

	check("parse: no mode", parse(&o, &err, 1, "melody") != 0 && err != NULL);
	check("parse: -d without device", parse(&o, &err, 2, "melody", "-d") != 0);
	check("parse: -d without mode", parse(&o, &err, 3, "melody", "-d", "/dev/dsp") != 0);
	check("parse: unknown mode", parse(&o, &err, 2, "melody", "song") != 0);
	check("parse: tune with args", parse(&o, &err, 3, "melody", "tune", "1") != 0);
	check("parse: too many args",
	    parse(&o, &err, 5, "melody", "tone", "440", "1", "2") != 0);
	check("parse: hz not a number", parse(&o, &err, 3, "melody", "tone", "abc") != 0);
	check("parse: hz trailing junk", parse(&o, &err, 3, "melody", "tone", "44x") != 0);
	check("parse: hz empty", parse(&o, &err, 3, "melody", "tone", "") != 0);
	check("parse: hz too low", parse(&o, &err, 3, "melody", "tone", "5") != 0);
	check("parse: hz too high", parse(&o, &err, 3, "melody", "tone", "30000") != 0);
	check("parse: hz nan", parse(&o, &err, 3, "melody", "tone", "nan") != 0);
	check("parse: hz overflow", parse(&o, &err, 3, "melody", "tone", "1e999") != 0);
	check("parse: seconds bad", parse(&o, &err, 4, "melody", "tone", "440", "x") != 0);
	check("parse: seconds zero", parse(&o, &err, 4, "melody", "tone", "440", "0") != 0);
	check("parse: seconds too long", parse(&o, &err, 4, "melody", "tone", "440", "601") != 0);
}
