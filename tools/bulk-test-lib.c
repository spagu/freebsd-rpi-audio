/* See bulk-test-lib.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bulk-test-lib.h"

/* The configuration message starts with MSG_CONFIG, the fifth value of the
 * vendor enum (error, oneway, async, sync, config, echo). */
#define BULK_MSG_CONFIG	4

static const size_t quickSizes[] = {
	1, 61, 64, 100, 4095, 4096, 4097, 3 * 4096 + 17, 65536 + 5,
	1048576 + 13,
};
static const size_t fullSizes[] = {
	1, 2, 61, 63, 64, 65, 100, 127, 4000, 4095, 4096, 4097, 8191, 8192,
	3 * 4096 + 17, 100000, 65536 + 5, 262144, 1048576 + 13,
	4 * 1048576 + 1, 8 * 1048576 + 7,
};
static const size_t quickOffsets[] = { 0, 3, 63, 4093 };
static const size_t fullOffsets[] = { 0, 1, 3, 32, 61, 63, 64, 4093 };

#define COUNT(a)	(sizeof(a) / sizeof((a)[0]))

void
bulkDefaults(struct BulkOptions *o)
{
	memset(o, 0, sizeof(*o));
	o->mode = BULK_MODE_RUN;
	o->profile = BULK_PROFILE_QUICK;
	strcpy(o->fourcc, "echo");
	strcpy(o->device, "/dev/vchiq");
	o->repeat = 1;
	o->rounds = BULK_ABORT_ROUNDS;
	o->timeoutSec = BULK_TIMEOUT_DEFAULT;
	o->maxSize = BULK_MAX_SIZE;
}

static int
fail(char *err, size_t errLen, const char *what, const char *arg)
{
	snprintf(err, errLen, "%s: %s", what, arg);
	return (-1);
}

/* Parses a positive decimal number; 0 on error. */
static unsigned long
number(const char *s)
{
	char *end;
	unsigned long v;

	if (*s < '0' || *s > '9')
		return (0);
	v = strtoul(s, &end, 10);
	return (*end == '\0' ? v : 0);
}

/* Applies one option that takes a text value. */
static int
setText(struct BulkOptions *o, char opt, const char *v, char *err,
    size_t errLen)
{
	if (opt == 'm') {
		if (strcmp(v, "run") == 0)
			o->mode = BULK_MODE_RUN;
		else if (strcmp(v, "abort") == 0)
			o->mode = BULK_MODE_ABORT;
		else if (strcmp(v, "probe") == 0)
			o->mode = BULK_MODE_PROBE;
		else
			return (fail(err, errLen, "unknown mode", v));
	} else if (opt == 'p') {
		if (strcmp(v, "quick") == 0)
			o->profile = BULK_PROFILE_QUICK;
		else if (strcmp(v, "full") == 0)
			o->profile = BULK_PROFILE_FULL;
		else
			return (fail(err, errLen, "unknown profile", v));
	} else if (opt == 's') {
		if (strlen(v) != 4)
			return (fail(err, errLen,
			    "service name is not four characters", v));
		strcpy(o->fourcc, v);
	} else {
		if (strlen(v) >= sizeof(o->device))
			return (fail(err, errLen, "device path too long", v));
		strcpy(o->device, v);
	}
	return (0);
}

/* Applies one option that takes a number. */
static int
setNumber(struct BulkOptions *o, char opt, const char *v, char *err,
    size_t errLen)
{
	unsigned long n = number(v);

	if (n == 0)
		return (fail(err, errLen, "not a positive number", v));
	if (opt == 'r')
		o->repeat = (unsigned)n;
	else if (opt == 'a')
		o->rounds = (unsigned)n;
	else if (opt == 't')
		o->timeoutSec = (unsigned)n;
	else
		o->maxSize = n > BULK_MAX_SIZE ? BULK_MAX_SIZE : (size_t)n;
	return (0);
}

int
bulkParseArgs(int argc, char **argv, struct BulkOptions *o, char *err,
    size_t errLen)
{
	int i, rc;

	bulkDefaults(o);
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (a[0] != '-' || a[1] == '\0' || a[2] != '\0')
			return (fail(err, errLen, "bad argument", a));
		if (a[1] == 'x') {
			o->txOnly = 1;
		} else if (a[1] == 'v') {
			o->verbose = 1;
		} else if (strchr("mpsdratM", a[1]) != NULL) {
			if (i + 1 >= argc)
				return (fail(err, errLen, "missing value for",
				    a));
			rc = strchr("mpsd", a[1]) != NULL ?
			    setText(o, a[1], argv[i + 1], err, errLen) :
			    setNumber(o, a[1], argv[i + 1], err, errLen);
			if (rc != 0)
				return (-1);
			i++;
		} else {
			return (fail(err, errLen, "unknown option", a));
		}
	}
	return (0);
}

int
bulkFourcc(const char *n)
{
	return ((n[0] << 24) | (n[1] << 16) | (n[2] << 8) | n[3]);
}

size_t
bulkBuildCases(const struct BulkOptions *o, struct BulkCase *out, size_t cap)
{
	const size_t *sizes, *offsets;
	size_t nSizes, nOffsets, s, f, n;

	if (o->profile == BULK_PROFILE_FULL) {
		sizes = fullSizes;
		nSizes = COUNT(fullSizes);
		offsets = fullOffsets;
		nOffsets = COUNT(fullOffsets);
	} else {
		sizes = quickSizes;
		nSizes = COUNT(quickSizes);
		offsets = quickOffsets;
		nOffsets = COUNT(quickOffsets);
	}
	n = 0;
	for (s = 0; s < nSizes; s++) {
		if (sizes[s] > o->maxSize)
			continue;
		for (f = 0; f < nOffsets && n < cap; f++) {
			out[n].size = sizes[s];
			out[n].offset = offsets[f];
			n++;
		}
	}
	return (n);
}

void
bulkMakeConfig(struct BulkEchoConfig *c, size_t blocksize, int txOnly)
{
	memset(c, 0, sizeof(*c));
	c->magic = BULK_MSG_CONFIG;
	c->blocksize = (int)blocksize;
	c->iters = 1;
	c->verify = 0;		/* the client compares the echo itself */
	c->echo = txOnly ? 0 : 1;
	c->alignSize = 1;
}

uint8_t
bulkPatternByte(uint32_t seed, size_t i)
{
	uint32_t v = ((uint32_t)i ^ (seed * 0x9e3779b1u)) * 2654435761u;

	return ((uint8_t)(v >> 24));
}

void
bulkFill(uint8_t *buf, size_t len, uint32_t seed)
{
	size_t i;

	for (i = 0; i < len; i++)
		buf[i] = bulkPatternByte(seed, i);
}

size_t
bulkFirstDiff(const uint8_t *got, size_t len, uint32_t seed)
{
	size_t i;

	for (i = 0; i < len; i++)
		if (got[i] != bulkPatternByte(seed, i))
			break;
	return (i);
}

void
bulkSetCanary(uint8_t *buf, size_t len)
{
	memset(buf, BULK_CANARY, len);
}

size_t
bulkCanaryDiff(const uint8_t *buf, size_t len)
{
	size_t i;

	for (i = 0; i < len; i++)
		if (buf[i] != BULK_CANARY)
			break;
	return (i);
}

void
bulkTallyAdd(struct BulkTally *t, int ok)
{
	t->total++;
	if (ok)
		t->passed++;
}

int
bulkTallyLine(char *out, size_t n, const char *label,
    const struct BulkTally *t)
{
	return (snprintf(out, n, "%s: %u of %u passed", label, t->passed,
	    t->total));
}

int
bulkCaseName(char *out, size_t n, const struct BulkCase *c)
{
	return (snprintf(out, n, "size=%zu offset=%zu", c->size, c->offset));
}
