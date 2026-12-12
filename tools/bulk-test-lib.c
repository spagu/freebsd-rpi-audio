/* See bulk-test-lib.h. */

#include <stdio.h>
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
static const size_t alignedSizes[] = {
	64, 128, 4096, 8192, 65536, 262144, 1048576, 4 * 1048576,
	8 * 1048576,
};
static const size_t alignedOffsets[] = { 0, 64, 128 };

#define COUNT(a)	(sizeof(a) / sizeof((a)[0]))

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

	if (o->profile == BULK_PROFILE_ALIGNED) {
		sizes = alignedSizes;
		nSizes = COUNT(alignedSizes);
		offsets = alignedOffsets;
		nOffsets = COUNT(alignedOffsets);
	} else if (o->profile == BULK_PROFILE_FULL) {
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
	if (o->hasOffset) {
		offsets = &o->offset;
		nOffsets = 1;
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
bulkMakeConfig(struct BulkEchoConfig *c, size_t blocksize, int txOnly,
    int verify)
{
	memset(c, 0, sizeof(*c));
	c->magic = BULK_MSG_CONFIG;
	c->blocksize = (int)blocksize;
	c->iters = 1;
	c->verify = verify;	/* the client compares the echo in any case */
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

void
bulkPoisonFill(uint8_t *buf, size_t len, uint32_t seed)
{
	bulkFill(buf, len, seed ^ BULK_POISON_SALT);
}

size_t
bulkPoisonDiff(const uint8_t *got, size_t len, uint32_t seed)
{
	return (bulkFirstDiff(got, len, seed ^ BULK_POISON_SALT));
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

int
bulkDiffBytes(char *out, size_t n, const uint8_t *got, size_t len, size_t at,
    uint32_t seed)
{
	size_t i, end;
	int w, total;

	end = at + BULK_DIFF_BYTES < len ? at + BULK_DIFF_BYTES : len;
	total = snprintf(out, n, "got");
	for (i = at; i < end; i++) {
		w = snprintf(out + total, (size_t)total < n ? n - total : 0,
		    " %02x", got[i]);
		total += w;
	}
	w = snprintf(out + total, (size_t)total < n ? n - total : 0,
	    ", expected");
	total += w;
	for (i = at; i < end; i++) {
		w = snprintf(out + total, (size_t)total < n ? n - total : 0,
		    " %02x", bulkPatternByte(seed, i));
		total += w;
	}
	return (total);
}

int
bulkMessageLine(char *out, size_t n, const uint8_t *data, size_t size)
{
	size_t i, end;
	int total;

	end = size < BULK_MSG_BYTES ? size : BULK_MSG_BYTES;
	total = snprintf(out, n, "message %zu bytes:", size);
	for (i = 0; i < end; i++)
		total += snprintf(out + total,
		    (size_t)total < n ? n - total : 0, " %02x", data[i]);
	return (total);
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
