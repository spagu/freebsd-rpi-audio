/* Option parser and case table tests of tests/bulk-test-test.c. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../tools/bulk-test-lib.h"
#include "bulk-test-test.h"

/* Runs the parser over a NULL-free list of arguments. */
static int
parse(struct BulkOptions *o, char *err, const char *a, const char *b,
    const char *c)
{
	char *argv[5];
	int argc = 1;

	argv[0] = (char *)"bulk-test";
	if (a != NULL)
		argv[argc++] = (char *)a;
	if (b != NULL)
		argv[argc++] = (char *)b;
	if (c != NULL)
		argv[argc++] = (char *)c;
	err[0] = '\0';
	return (bulkParseArgs(argc, argv, o, err, 128));
}

/* Four arguments, two options. */
static int
parseFour(struct BulkOptions *o, char *err, const char *a, const char *b,
    const char *c, const char *d)
{
	char *argv[6] = { (char *)"bulk-test", (char *)a, (char *)b,
	    (char *)c, (char *)d, NULL };

	err[0] = '\0';
	return (bulkParseArgs(5, argv, o, err, 128));
}

void
testParse(void)
{
	struct BulkOptions o;
	char err[128];

	CHECK("defaults", parse(&o, err, NULL, NULL, NULL) == 0 &&
	    o.mode == BULK_MODE_RUN && o.profile == BULK_PROFILE_QUICK &&
	    strcmp(o.fourcc, "echo") == 0 &&
	    strcmp(o.device, "/dev/vchiq") == 0 && o.repeat == 1 &&
	    o.rounds == BULK_ABORT_ROUNDS &&
	    o.timeoutSec == BULK_TIMEOUT_DEFAULT &&
	    o.maxSize == BULK_MAX_SIZE && !o.txOnly && !o.verbose && !o.verify);
	CHECK("mode abort", parse(&o, err, "-m", "abort", NULL) == 0 &&
	    o.mode == BULK_MODE_ABORT);
	CHECK("mode probe", parse(&o, err, "-m", "probe", NULL) == 0 &&
	    o.mode == BULK_MODE_PROBE);
	CHECK("mode run", parse(&o, err, "-m", "run", NULL) == 0 &&
	    o.mode == BULK_MODE_RUN);
	CHECK("mode unknown", parse(&o, err, "-m", "fly", NULL) == -1 &&
	    strcmp(err, "unknown mode: fly") == 0);
	CHECK("profile full", parse(&o, err, "-p", "full", NULL) == 0 &&
	    o.profile == BULK_PROFILE_FULL);
	CHECK("profile quick", parse(&o, err, "-p", "quick", NULL) == 0 &&
	    o.profile == BULK_PROFILE_QUICK);
	CHECK("profile unknown", parse(&o, err, "-p", "slow", NULL) == -1);
	CHECK("service name", parse(&o, err, "-s", "func", NULL) == 0 &&
	    strcmp(o.fourcc, "func") == 0);
	CHECK("service name length", parse(&o, err, "-s", "echoes", NULL) == -1);
	CHECK("device", parse(&o, err, "-d", "/dev/x", NULL) == 0 &&
	    strcmp(o.device, "/dev/x") == 0);
	CHECK("device too long", parse(&o, err, "-d",
	    "/dev/0123456789012345678901234567890123456789012345678901234567890123",
	    NULL) == -1);
	CHECK("repeat", parse(&o, err, "-r", "7", NULL) == 0 && o.repeat == 7);
	CHECK("rounds", parse(&o, err, "-a", "3", NULL) == 0 && o.rounds == 3);
	CHECK("timeout", parse(&o, err, "-t", "2", NULL) == 0 &&
	    o.timeoutSec == 2);
	CHECK("max size", parse(&o, err, "-M", "5000", NULL) == 0 &&
	    o.maxSize == 5000);
	CHECK("max size capped", parse(&o, err, "-M", "99999999999", NULL) == 0 &&
	    o.maxSize == BULK_MAX_SIZE);
	CHECK("profile aligned", parse(&o, err, "-p", "aligned", NULL) == 0 &&
	    o.profile == BULK_PROFILE_ALIGNED);
	CHECK("offset", parse(&o, err, "-o", "64", NULL) == 0 && o.hasOffset &&
	    o.offset == 64);
	CHECK("offset zero", parse(&o, err, "-o", "0", NULL) == 0 &&
	    o.hasOffset && o.offset == 0);
	CHECK("offset default", parse(&o, err, NULL, NULL, NULL) == 0 &&
	    !o.hasOffset);
	CHECK("offset text", parse(&o, err, "-o", "3x", NULL) == -1);
	CHECK("offset sign", parse(&o, err, "-o", "-3", NULL) == -1);
	CHECK("offset not below a page", parse(&o, err, "-o", "4096", NULL) ==
	    -1 && strcmp(err, "offset is not below a page: 4096") == 0);
	CHECK("aligned profile refuses offset 3",
	    parseFour(&o, err, "-p", "aligned", "-o", "3") == -1 &&
	    strcmp(err, "the aligned profile needs a multiple of 64 for: -o")
	    == 0);
	CHECK("offset before the aligned profile is refused too",
	    parseFour(&o, err, "-o", "3", "-p", "aligned") == -1);
	CHECK("aligned profile takes offset 128",
	    parseFour(&o, err, "-p", "aligned", "-o", "128") == 0 &&
	    o.offset == 128);
	CHECK("number zero", parse(&o, err, "-r", "0", NULL) == -1);
	CHECK("number text", parse(&o, err, "-r", "3x", NULL) == -1);
	CHECK("number sign", parse(&o, err, "-r", "-3", NULL) == -1);
	CHECK("flags", parse(&o, err, "-x", "-v", NULL) == 0 && o.txOnly &&
	    o.verbose);
	CHECK("verify flag", parse(&o, err, "-V", NULL, NULL) == 0 &&
	    o.verify && !o.txOnly);
	CHECK("missing value", parse(&o, err, "-r", NULL, NULL) == -1 &&
	    strcmp(err, "missing value for: -r") == 0);
	CHECK("unknown option", parse(&o, err, "-z", NULL, NULL) == -1);
	CHECK("not an option", parse(&o, err, "run", NULL, NULL) == -1);
	CHECK("lone dash", parse(&o, err, "-", NULL, NULL) == -1);
	CHECK("long option", parse(&o, err, "-xx", NULL, NULL) == -1);
}

void
testCases(void)
{
	struct BulkOptions o;
	struct BulkCase c[BULK_MAX_CASES];
	size_t n, i;
	int unaligned = 0, bigger = 0, small = 0;

	bulkDefaults(&o);
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("quick table is 10 sizes x 4 offsets", n == 40);
	for (i = 0; i < n; i++) {
		unaligned += c[i].offset != 0;
		bigger += c[i].size >= 1048576;
		small += c[i].size < BULK_PAGE;
		if (c[i].offset >= BULK_PAGE)
			break;
	}
	CHECK("quick has offsets, MiB sizes and sub-page sizes",
	    i == n && unaligned > 0 && bigger > 0 && small > 0);
	CHECK("quick has a size that is not a multiple of 4",
	    c[0].size == 1 && c[4].size == 61);
	o.profile = BULK_PROFILE_FULL;
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("full table is 21 sizes x 8 offsets", n == 168);
	o.maxSize = 4096;
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("max size drops the larger cases", n > 0 && n < 168 &&
	    c[n - 1].size <= 4096);
	o.maxSize = 0;
	CHECK("max size below every case", bulkBuildCases(&o, c, 10) == 0);
	o.maxSize = BULK_MAX_SIZE;
	CHECK("capacity limits the table", bulkBuildCases(&o, c, 5) == 5);
	CHECK("all sizes within the driver limit",
	    (o.maxSize = BULK_MAX_SIZE, bulkBuildCases(&o, c, BULK_MAX_CASES) ==
	    168 && c[167].size <= BULK_MAX_SIZE));
}

void
testAligned(void)
{
	struct BulkOptions o;
	struct BulkCase c[BULK_MAX_CASES];
	size_t n, i;
	int ok = 1;

	bulkDefaults(&o);
	o.profile = BULK_PROFILE_ALIGNED;
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("aligned table is 9 sizes x 3 offsets", n == 27);
	for (i = 0; i < n; i++)
		ok &= c[i].size % BULK_ALIGN == 0 &&
		    c[i].offset % BULK_ALIGN == 0 &&
		    c[i].offset + c[i].size > 0;
	CHECK("aligned cases start and end on 64 bytes", ok);
	o.hasOffset = 1;
	o.offset = 128;
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("one offset gives one case per size", n == 9 &&
	    c[0].offset == 128 && c[8].offset == 128);
	o.profile = BULK_PROFILE_QUICK;
	o.offset = 0;
	n = bulkBuildCases(&o, c, BULK_MAX_CASES);
	CHECK("offset zero on the quick sizes", n == 10 && c[3].offset == 0 &&
	    c[1].size == 61);
}
