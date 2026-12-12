/*
 * Shared counters, CHECK and test groups of tests/bulk-test-test.c.  The
 * groups are defined in bulk-test-test-parse.c, bulk-test-test-data.c
 * and bulk-test-test-wait.c;
 * the counters in bulk-test-test.c.
 */
#ifndef BULK_TEST_TEST_H
#define BULK_TEST_TEST_H

#include <stdio.h>

extern int total, passed;

#define CHECK(name, cond) do {						\
	total++;							\
	if (cond) {							\
		passed++;						\
		printf("PASS %s\n", name);				\
	} else {							\
		printf("FAIL %s\n", name);				\
	}								\
} while (0)

void testParse(void);
void testCases(void);
void testAligned(void);
void testPoison(void);
void testConfig(void);
void testPattern(void);
void testDiffBytes(void);
void testMessageLine(void);
void testCanary(void);
void testTally(void);
void testWait(void);

#endif /* BULK_TEST_TEST_H */
