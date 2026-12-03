/* The completion thread of bulk-test; see bulk-test-client.h. */

#include <sys/ioctl.h>

#include <errno.h>
#include <pthread.h>
#include <signal.h>

#include "bulk-test-client.h"

#define MSG_BUFS	4
#define COMPLETIONS	8

struct BulkWait bulkSeen;

static int fd = -1;
static pthread_t thread;

/* Counts the reasons the test waits for; the others are ignored. */
static void
noteCompletion(VCHIQ_REASON_T reason)
{
	switch (reason) {
	case VCHIQ_MESSAGE_AVAILABLE:
		bulkWaitNote(&bulkSeen, BULK_EVENT_MESSAGE);
		break;
	case VCHIQ_BULK_TRANSMIT_DONE:
	case VCHIQ_BULK_RECEIVE_DONE:
		bulkWaitNote(&bulkSeen, BULK_EVENT_DONE);
		break;
	case VCHIQ_BULK_TRANSMIT_ABORTED:
	case VCHIQ_BULK_RECEIVE_ABORTED:
		bulkWaitNote(&bulkSeen, BULK_EVENT_ABORTED);
		break;
	default:
		break;
	}
}

/*
 * The driver delivers messages, bulk completions and closures only to a
 * thread that waits in AWAIT_COMPLETION; this one counts messages and bulk
 * ends and does nothing else.
 */
static void *
completionThread(void *arg)
{
	static char store[MSG_BUFS][VCHIQ_SLOT_SIZE];
	VCHIQ_COMPLETION_DATA_T comp[COMPLETIONS];
	VCHIQ_AWAIT_COMPLETION_T await;
	void *bufs[MSG_BUFS];
	sigset_t set;
	int i;

	(void)arg;
	sigemptyset(&set);
	sigaddset(&set, SIGALRM);
	pthread_sigmask(SIG_BLOCK, &set, NULL);
	for (;;) {
		for (i = 0; i < MSG_BUFS; i++)
			bufs[i] = store[i];
		await.count = COMPLETIONS;
		await.buf = comp;
		await.msgbufsize = VCHIQ_SLOT_SIZE;
		await.msgbufcount = MSG_BUFS;
		await.msgbufs = bufs;
		if (ioctl(fd, VCHIQ_IOC_AWAIT_COMPLETION, &await) < 0) {
			if (errno == EINTR)
				continue;
			return (NULL);
		}
		for (i = 0; i < (int)await.count; i++)
			noteCompletion(comp[i].reason);
	}
}


void
vcCompletionStart(int device)
{
	fd = device;
	bulkWaitInit(&bulkSeen);
	pthread_create(&thread, NULL, completionThread, NULL);
}

void
vcCompletionJoin(void)
{
	pthread_join(thread, NULL);
}
