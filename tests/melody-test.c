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
 * Host tests of tools/melody-synth.c.  Prints PASS/FAIL per case and
 * "N of M passed"; exit status is non-zero if any case failed.  The groups
 * are in melody-test-synth.c and melody-test-parse.c.
 */
#include <stdio.h>

#include "melody-test.h"

int
main(void)
{
	testFrequency();
	testFillSine();
	testPhaseContinuation();
	testFade();
	testSilence();
	testTune();
	testParseOk();
	testParseBad();
	printf("%d of %d passed\n", passed, total);
	return passed == total ? 0 : 1;
}
