/* The abort mode of bulk-test; see bulk-test-client.h. */

#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "bulk-test-client.h"

/* The blocked receive of the abort mode. */
struct Pending {
	unsigned handle;
	uint8_t *data;
	size_t size;
	volatile int done;
	volatile int result;
};

static void *
pendingThread(void *arg)
{
	struct Pending *p = arg;

	p->result = vcBulk(p->handle, VCHIQ_IOC_QUEUE_BULK_RECEIVE, p->data,
	    p->size);
	p->done = 1;
	return (NULL);
}

/* One abort round; returns 1 when closing the service released the call. */
static int
abortRound(void)
{
	const struct BulkCase c = { 100000, 61 };
	struct timespec tenth = { 0, 100000000 };
	struct Buffer rx;
	struct Pending p;
	pthread_t thread;
	unsigned i, handle;
	int ok = 0;

	if (bulkBufferAlloc(&rx, &c) != 0)
		return (0);
	handle = vcOpenService();
	if (handle == NO_HANDLE || vcConfigure(handle, c.size) != 0)
		goto out;
	p.handle = handle;
	p.data = rx.data;
	p.size = c.size;
	p.done = 0;
	p.result = 0;
	/* The call waits for the end of the receive, which only the close
	 * brings (aborted: ECANCELED), or for the timeout; this thread then
	 * reports. */
	pthread_create(&thread, NULL, pendingThread, &p);
	for (i = 0; i < 10; i++)
		nanosleep(&tenth, NULL);
	vcCloseService(handle);
	for (i = 0; i < bulkOpt.timeoutSec * 10 && !p.done; i++)
		nanosleep(&tenth, NULL);
	if (vcStuck() || !p.done)
		printf("  the pending receive was not released by the close\n");
	else if (p.result == 0)
		printf("  the pending receive completed\n");
	else {
		printf("  pending receive ended with: %s\n",
		    strerror(p.result));
		ok = 1;
	}
	if (p.done)
		pthread_join(thread, NULL);
out:
	free(rx.base);
	return (ok);
}

int
bulkModeAbort(void)
{
	struct BulkTally tally = { 0, 0 };
	char line[96];
	unsigned i;
	int ok;

	for (i = 1; i <= bulkOpt.rounds; i++) {
		printf("RUN  abort %u\n", i);
		ok = abortRound();
		bulkTallyAdd(&tally, ok);
		printf("%s abort %u\n", ok ? "PASS" : "FAIL", i);
	}
	bulkTallyLine(line, sizeof(line), "abort", &tally);
	puts(line);
	return (tally.passed == tally.total ? 0 : 1);
}
