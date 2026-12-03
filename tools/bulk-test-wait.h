/*
 * What the completion thread of bulk-test has seen, and timed waits for it.
 * Kernel-independent (POSIX threads only): tests/bulk-test-test.c tests it
 * on any host.  The device side is in bulk-test-vchiq.c.
 */

#ifndef BULK_TEST_WAIT_H
#define BULK_TEST_WAIT_H

#include <pthread.h>

enum BulkEvent {
	BULK_EVENT_MESSAGE,	/* a message of the service arrived */
	BULK_EVENT_DONE,	/* a bulk transfer completed */
	BULK_EVENT_ABORTED	/* a bulk transfer was aborted */
};

struct BulkWait {
	pthread_mutex_t lock;
	pthread_cond_t cond;
	unsigned messages;
	unsigned ended;		/* done and aborted together */
	unsigned aborted;
};

/* The counters at one moment; waits look for events after it. */
struct BulkMark {
	unsigned messages;
	unsigned ended;
	unsigned aborted;
};

void bulkWaitInit(struct BulkWait *w);

/* Called by the completion thread for each event. */
void bulkWaitNote(struct BulkWait *w, enum BulkEvent e);

/* Takes the mark that the two waits below compare with. */
void bulkWaitMark(struct BulkWait *w, struct BulkMark *m);

/* Waits for a message after the mark; 0, or ETIMEDOUT after sec seconds. */
int bulkWaitMessage(struct BulkWait *w, const struct BulkMark *m,
    unsigned sec);

/*
 * Waits for a bulk transfer to end after the mark: 0 when it completed,
 * ECANCELED when it was aborted, ETIMEDOUT after sec seconds.  The call
 * never blocks longer than sec, whatever the driver does.
 */
int bulkWaitEnded(struct BulkWait *w, const struct BulkMark *m, unsigned sec);

#endif
