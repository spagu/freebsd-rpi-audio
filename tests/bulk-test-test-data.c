/* Config, pattern, canary and tally tests of tests/bulk-test-test.c. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../tools/bulk-test-lib.h"
#include "bulk-test-test.h"

void
testConfig(void)
{
	struct BulkEchoConfig c;

	bulkMakeConfig(&c, 4097, 0);
	CHECK("config echo", c.magic == 4 && c.blocksize == 4097 &&
	    c.iters == 1 && c.verify == 0 && c.echo == 1 && c.alignSize == 1 &&
	    c.clientAlign == 0 && c.serverAlign == 0 &&
	    c.clientMessageQuota == 0 && c.serverMessageQuota == 0);
	bulkMakeConfig(&c, 10, 1);
	CHECK("config transmit only", c.echo == 0 && c.blocksize == 10);
	CHECK("config is ten ints", sizeof(c) == 10 * sizeof(int));
	CHECK("fourcc", bulkFourcc("echo") == 0x6563686f);
}

void
testPattern(void)
{
	uint8_t a[300], b[300];
	size_t i;
	int same = 1;

	bulkFill(a, sizeof(a), 5);
	CHECK("pattern is reproducible",
	    bulkFirstDiff(a, sizeof(a), 5) == sizeof(a));
	CHECK("pattern byte matches fill", a[17] == bulkPatternByte(5, 17));
	CHECK("another seed differs", bulkFirstDiff(a, sizeof(a), 6) < 8);
	a[123] ^= 1;
	CHECK("first difference is found", bulkFirstDiff(a, sizeof(a), 5) == 123);
	a[123] ^= 1;
	memcpy(b, a + 1, sizeof(a) - 1);
	CHECK("a copy shifted by one byte differs",
	    bulkFirstDiff(b, sizeof(a) - 1, 5) < 16);
	for (i = 1; i < 64; i++)
		same &= bulkPatternByte(5, i) == bulkPatternByte(5, 0);
	CHECK("pattern is not constant", !same);
	CHECK("empty buffer", bulkFirstDiff(a, 0, 5) == 0);
}

void
testCanary(void)
{
	uint8_t g[64];

	bulkSetCanary(g, sizeof(g));
	CHECK("canary intact", bulkCanaryDiff(g, sizeof(g)) == sizeof(g));
	g[40] = 0;
	CHECK("canary damage found", bulkCanaryDiff(g, sizeof(g)) == 40);
	g[0] = BULK_POISON;
	CHECK("damage at the first byte", bulkCanaryDiff(g, sizeof(g)) == 0);
	CHECK("empty range", bulkCanaryDiff(g, 0) == 0);
}

void
testTally(void)
{
	struct BulkTally t = { 0, 0 };
	struct BulkCase c = { 4097, 61 };
	char line[64];
	int n;

	bulkTallyAdd(&t, 1);
	bulkTallyAdd(&t, 0);
	bulkTallyAdd(&t, 1);
	n = bulkTallyLine(line, sizeof(line), "run", &t);
	CHECK("tally line", strcmp(line, "run: 2 of 3 passed") == 0 &&
	    n == (int)strlen(line));
	n = bulkCaseName(line, sizeof(line), &c);
	CHECK("case name", strcmp(line, "size=4097 offset=61") == 0 &&
	    n == (int)strlen(line));
}
