/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/* Counters and check helpers of tests/melody-test.c. */
#include <math.h>
#include <stdio.h>

#include "melody-test.h"

int total, passed;

void
check(const char *name, int ok)
{
	total++;
	if (ok)
		passed++;
	printf("%s %s\n", ok ? "PASS" : "FAIL", name);
}

int
near(double a, double b, double eps)
{
	return fabs(a - b) <= eps;
}
