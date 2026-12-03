/* Counters and timed waits of bulk-test; see bulk-test-wait.h. */

#include <errno.h>
#include <time.h>

#include "bulk-test-wait.h"

void
bulkWaitInit(struct BulkWait *w)
{
	pthread_mutex_init(&w->lock, NULL);
	pthread_cond_init(&w->cond, NULL);
	w->messages = w->ended = w->aborted = 0;
}

void
bulkWaitNote(struct BulkWait *w, enum BulkEvent e)
{
	pthread_mutex_lock(&w->lock);
	if (e == BULK_EVENT_MESSAGE)
		w->messages++;
	else {
		w->ended++;
		if (e == BULK_EVENT_ABORTED)
			w->aborted++;
	}
	pthread_cond_broadcast(&w->cond);
	pthread_mutex_unlock(&w->lock);
}

void
bulkWaitMark(struct BulkWait *w, struct BulkMark *m)
{
	pthread_mutex_lock(&w->lock);
	m->messages = w->messages;
	m->ended = w->ended;
	m->aborted = w->aborted;
	pthread_mutex_unlock(&w->lock);
}

/* The absolute time sec seconds from now, for pthread_cond_timedwait. */
static void
deadline(struct timespec *until, unsigned sec)
{
	clock_gettime(CLOCK_REALTIME, until);
	until->tv_sec += sec;
}

int
bulkWaitMessage(struct BulkWait *w, const struct BulkMark *m, unsigned sec)
{
	struct timespec until;
	int rc = 0;

	deadline(&until, sec);
	pthread_mutex_lock(&w->lock);
	while (w->messages == m->messages && rc == 0)
		rc = pthread_cond_timedwait(&w->cond, &w->lock, &until);
	pthread_mutex_unlock(&w->lock);
	return (rc == 0 ? 0 : ETIMEDOUT);
}

int
bulkWaitEnded(struct BulkWait *w, const struct BulkMark *m, unsigned sec)
{
	struct timespec until;
	int rc = 0;

	deadline(&until, sec);
	pthread_mutex_lock(&w->lock);
	while (w->ended == m->ended && rc == 0)
		rc = pthread_cond_timedwait(&w->cond, &w->lock, &until);
	if (rc == 0)
		rc = w->aborted != m->aborted ? ECANCELED : 0;
	else
		rc = ETIMEDOUT;
	pthread_mutex_unlock(&w->lock);
	return (rc);
}
