/*
 * Host tests for tools/bulk-test-lib.c.  Prints PASS/FAIL per check and
 * "N of M passed"; exit status is non-zero if any check failed.  The groups
 * are in bulk-test-test-parse.c and bulk-test-test-data.c.
 */

#include <stdio.h>

#include "bulk-test-test.h"

int total, passed;

int
main(void)
{
	testParse();
	testCases();
	testConfig();
	testPattern();
	testCanary();
	testTally();
	printf("%d of %d passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
