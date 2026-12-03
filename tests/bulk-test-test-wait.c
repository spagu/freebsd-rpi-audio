/* Tests of tools/bulk-test-wait.c: counters and the timed waits. */

#include <errno.h>
#include <pthread.h>
#include <time.h>

#include "../tools/bulk-test-wait.h"
#include "bulk-test-test.h"

/* Notes one event after a short pause, as the completion thread would. */
static void *
lateNote(void *arg)
{
	struct timespec pause = { 0, 50 * 1000 * 1000 };
	struct BulkWait *w = arg;

	nanosleep(&pause, NULL);
	bulkWaitNote(w, BULK_EVENT_DONE);
	return (NULL);
}

void
testWait(void)
{
	struct BulkWait w;
	struct BulkMark m;
	pthread_t t;

	bulkWaitInit(&w);
	bulkWaitMark(&w, &m);
	CHECK("no message: timeout", bulkWaitMessage(&w, &m, 0) == ETIMEDOUT);
	CHECK("no bulk end: timeout", bulkWaitEnded(&w, &m, 0) == ETIMEDOUT);

	bulkWaitNote(&w, BULK_EVENT_MESSAGE);
	CHECK("message after the mark", bulkWaitMessage(&w, &m, 0) == 0);
	CHECK("a message is no bulk end", bulkWaitEnded(&w, &m, 0) == ETIMEDOUT);

	bulkWaitMark(&w, &m);
	CHECK("an earlier message is not seen again",
	    bulkWaitMessage(&w, &m, 0) == ETIMEDOUT);

	bulkWaitNote(&w, BULK_EVENT_DONE);
	CHECK("bulk done", bulkWaitEnded(&w, &m, 0) == 0);
	bulkWaitMark(&w, &m);
	bulkWaitNote(&w, BULK_EVENT_ABORTED);
	CHECK("bulk aborted", bulkWaitEnded(&w, &m, 0) == ECANCELED);
	bulkWaitMark(&w, &m);
	CHECK("an earlier abort does not cancel the next wait",
	    bulkWaitEnded(&w, &m, 0) == ETIMEDOUT);

	/* The wait is released by another thread well before the limit. */
	bulkWaitMark(&w, &m);
	pthread_create(&t, NULL, lateNote, &w);
	CHECK("bulk done during the wait", bulkWaitEnded(&w, &m, 5) == 0);
	pthread_join(t, NULL);
}
