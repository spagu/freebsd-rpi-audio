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

	bulkMakeConfig(&c, 4097, 0, 0);
	CHECK("config echo", c.magic == 4 && c.blocksize == 4097 &&
	    c.iters == 1 && c.verify == 0 && c.echo == 1 && c.alignSize == 1 &&
	    c.clientAlign == 0 && c.serverAlign == 0 &&
	    c.clientMessageQuota == 0 && c.serverMessageQuota == 0);
	bulkMakeConfig(&c, 10, 1, 0);
	CHECK("config transmit only", c.echo == 0 && c.blocksize == 10);
	bulkMakeConfig(&c, 10, 0, 1);
	CHECK("config verify", c.verify == 1 && c.echo == 1);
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
testPoison(void)
{
	uint8_t a[64], b[64];
	uint32_t seed;
	int overlap = 0;

	bulkPoisonFill(a, sizeof(a), 5);
	CHECK("fresh poison is untouched", bulkPoisonDiff(a, sizeof(a), 5) ==
	    sizeof(a));
	CHECK("poison is not the transmit pattern",
	    bulkFirstDiff(a, sizeof(a), 5) < 4);
	bulkPoisonFill(b, sizeof(b), 6);
	CHECK("poison differs between runs", memcmp(a, b, sizeof(a)) != 0);
	CHECK("another run's poison is not recognised as untouched",
	    bulkPoisonDiff(b, sizeof(b), 5) < 4);
	a[17] ^= 1;
	CHECK("a changed byte is found", bulkPoisonDiff(a, sizeof(a), 5) == 17);
	for (seed = 1; seed < 100; seed++) {
		bulkPoisonFill(a, sizeof(a), seed);
		overlap += bulkFirstDiff(a, sizeof(a), seed) == sizeof(a);
	}
	CHECK("poison never equals the pattern of its seed", overlap == 0);
	CHECK("empty buffer is untouched", bulkPoisonDiff(a, 0, 5) == 0);
}

void
testDiffBytes(void)
{
	uint8_t a[16];
	char line[128], want[128], small[8];
	int n;

	memset(a, 0x5a, sizeof(a));
	n = bulkDiffBytes(line, sizeof(line), a, sizeof(a), 0, 5);
	snprintf(want, sizeof(want),
	    "got 5a 5a 5a 5a 5a 5a 5a 5a, expected"
	    " %02x %02x %02x %02x %02x %02x %02x %02x",
	    bulkPatternByte(5, 0), bulkPatternByte(5, 1),
	    bulkPatternByte(5, 2), bulkPatternByte(5, 3),
	    bulkPatternByte(5, 4), bulkPatternByte(5, 5),
	    bulkPatternByte(5, 6), bulkPatternByte(5, 7));
	CHECK("diff shows eight bytes of each", strcmp(line, want) == 0);
	CHECK("diff length", n == (int)strlen(want));
	bulkDiffBytes(line, sizeof(line), a, 2, 1, 5);
	snprintf(want, sizeof(want), "got 5a, expected %02x",
	    bulkPatternByte(5, 1));
	CHECK("diff stops at the end of the buffer", strcmp(line, want) == 0);
	n = bulkDiffBytes(small, sizeof(small), a, sizeof(a), 0, 5);
	/* "got" + 8 x " xx" + ", expected" + 8 x " xx" = 3 + 24 + 10 + 24 */
	CHECK("diff truncates and reports the full length",
	    strcmp(small, "got 5a ") == 0 && n == 61);
}

void
testMessageLine(void)
{
	uint8_t m[20];
	char line[128], small[12];
	int n;
	size_t i;

	for (i = 0; i < sizeof(m); i++)
		m[i] = (uint8_t)i;
	bulkMessageLine(line, sizeof(line), m, 3);
	CHECK("message line short", strcmp(line,
	    "message 3 bytes: 00 01 02") == 0);
	n = bulkMessageLine(line, sizeof(line), m, sizeof(m));
	CHECK("message line stops at sixteen bytes", strcmp(line,
	    "message 20 bytes: 00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f")
	    == 0 && n == (int)strlen(line));
	n = bulkMessageLine(small, sizeof(small), m, 2);
	CHECK("message line truncates and reports the full length",
	    strcmp(small, "message 2 b") == 0 && n == 22);
	bulkMessageLine(line, sizeof(line), m, 0);
	CHECK("empty message", strcmp(line, "message 0 bytes:") == 0);
}

void
testCanary(void)
{
	uint8_t g[64];

	bulkSetCanary(g, sizeof(g));
	CHECK("canary intact", bulkCanaryDiff(g, sizeof(g)) == sizeof(g));
	g[40] = 0;
	CHECK("canary damage found", bulkCanaryDiff(g, sizeof(g)) == 40);
	g[0] = 0x5a;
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
