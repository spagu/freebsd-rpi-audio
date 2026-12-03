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
 * Shared helpers and test groups of tests/melody-test.c.  The groups are
 * defined in melody-test-synth.c and melody-test-parse.c; the counters and
 * check() in melody-test-util.c.
 */
#ifndef MELODY_TEST_H
#define MELODY_TEST_H

extern int total, passed;

/* Counts one check and prints PASS or FAIL with its name. */
void check(const char *name, int ok);

/* Returns whether a and b differ by at most eps. */
int near(double a, double b, double eps);

void testFrequency(void);
void testFillSine(void);
void testPhaseContinuation(void);
void testFade(void);
void testSilence(void);
void testTune(void);
void testParseOk(void);
void testParseBad(void);

#endif /* MELODY_TEST_H */
