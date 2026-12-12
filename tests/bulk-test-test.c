/*
 * Host tests for tools/bulk-test-lib.c.  Prints PASS/FAIL per check and
 * "N of M passed"; exit status is non-zero if any check failed.  The groups
 * are in bulk-test-test-parse.c, bulk-test-test-data.c and
 * bulk-test-test-wait.c.
 */

#include <stdio.h>

#include "bulk-test-test.h"

int total, passed;

int
main(void)
{
	testParse();
	testCases();
	testAligned();
	testConfig();
	testPattern();
	testPoison();
	testDiffBytes();
	testMessageLine();
	testCanary();
	testTally();
	testWait();
	printf("%d of %d passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
