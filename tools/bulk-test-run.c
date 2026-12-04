/* The run and probe modes of bulk-test; see bulk-test-client.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bulk-test-client.h"

int
bulkBufferAlloc(struct Buffer *b, const struct BulkCase *c)
{
	b->span = (BULK_PAGE + c->offset + c->size + BULK_GUARD +
	    BULK_PAGE - 1) / BULK_PAGE * BULK_PAGE;
	if (posix_memalign((void **)&b->base, BULK_PAGE, b->span) != 0)
		return (-1);
	bulkSetCanary(b->base, b->span);
	b->data = b->base + BULK_PAGE + c->offset;
	return (0);
}

/* Checks the receive buffer: the data, then the bytes around it. */
static const char *
checkReceive(const struct Buffer *b, const struct BulkCase *c, uint32_t seed,
    size_t *at)
{
	*at = bulkFirstDiff(b->data, c->size, seed);
	if (*at != c->size)
		return ("data differs at byte");
	*at = bulkCanaryDiff(b->base, b->data - b->base);
	if (*at != (size_t)(b->data - b->base))
		return ("canary before the buffer damaged at byte");
	*at = bulkCanaryDiff(b->data + c->size,
	    b->span - (b->data - b->base) - c->size);
	if (*at != b->span - (b->data - b->base) - c->size)
		return ("canary after the buffer damaged at byte");
	return (NULL);
}

/* One run: open, configure, transmit, receive, compare. */
static int
runCase(const struct BulkCase *c, uint32_t seed)
{
	struct Buffer tx, rx;
	const char *what = NULL;
	size_t at = 0;
	unsigned handle;
	int err, ok = 0;

	if (bulkBufferAlloc(&tx, c) != 0 || bulkBufferAlloc(&rx, c) != 0) {
		printf("out of memory\n");
		return (0);
	}
	bulkFill(tx.data, c->size, seed);
	memset(rx.data, BULK_POISON, c->size);
	handle = vcOpenService();
	if (handle != NO_HANDLE) {
		if (vcConfigure(handle, c->size) != 0)
			what = "configuration failed";
		else if ((err = vcBulk(handle, VCHIQ_IOC_QUEUE_BULK_TRANSMIT,
		    tx.data, c->size)) != 0)
			what = strerror(err);
		else if (bulkOpt.txOnly)
			ok = 1;
		else if ((err = vcBulk(handle, VCHIQ_IOC_QUEUE_BULK_RECEIVE,
		    rx.data, c->size)) != 0)
			what = strerror(err);
		else if ((what = checkReceive(&rx, c, seed, &at)) == NULL)
			ok = 1;
		/* A service the firmware may still use is not closed. */
		if (!vcStuck())
			vcCloseService(handle);
	} else {
		what = "service not opened";
	}
	if (!ok)
		printf("  %s %zu\n", what, at);
	if (!ok && at < c->size && rx.data[at] != bulkPatternByte(seed, at)) {
		char line[128];

		bulkDiffBytes(line, sizeof(line), rx.data, c->size, at, seed);
		printf("  %s\n", line);
	}
	free(tx.base);
	free(rx.base);
	return (ok);
}

int
bulkModeRun(void)
{
	struct BulkCase cases[BULK_MAX_CASES];
	struct BulkTally tally = { 0, 0 };
	char name[64], line[96];
	size_t n, i;
	unsigned r;
	int ok;

	n = bulkBuildCases(&bulkOpt, cases, BULK_MAX_CASES);
	for (r = 0; r < bulkOpt.repeat; r++) {
		for (i = 0; i < n; i++) {
			bulkCaseName(name, sizeof(name), &cases[i]);
			printf("RUN  %s\n", name);
			ok = runCase(&cases[i], (uint32_t)(r * n + i + 1));
			bulkTallyAdd(&tally, ok);
			printf("%s %s\n", ok ? "PASS" : "FAIL", name);
			if (vcStuck()) {
				printf("stopped: the firmware did not answer in "
				    "%u s, the service is left open\n",
				    bulkOpt.timeoutSec);
				r = bulkOpt.repeat;
				break;
			}
		}
	}
	bulkTallyLine(line, sizeof(line), "run", &tally);
	puts(line);
	return (tally.passed == tally.total ? 0 : 1);
}

int
bulkModeProbe(void)
{
	struct BulkTally tally = { 0, 0 };
	char line[96];
	unsigned handle;
	int ok = 0;

	handle = vcOpenService();
	if (handle != NO_HANDLE) {
		ok = vcConfigure(handle, BULK_PAGE) == 0;
		if (!vcStuck())
			vcCloseService(handle);
	}
	bulkTallyAdd(&tally, ok);
	bulkTallyLine(line, sizeof(line), "probe", &tally);
	puts(line);
	return (ok ? 0 : 1);
}
