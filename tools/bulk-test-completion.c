/* The completion thread of bulk-test; see bulk-test-client.h. */

#include <sys/ioctl.h>

#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>

#include "bulk-test-client.h"

#define MSG_BUFS	4
#define COMPLETIONS	8

struct BulkWait bulkSeen;

static int fd = -1;
static pthread_t thread;

/* With -v, print what the service sent. */
static void
printMessage(const VCHIQ_HEADER_T *header)
{
	char line[16 + 4 * BULK_MSG_BYTES];

	if (!bulkOpt.verbose || header == NULL)
		return;
	bulkMessageLine(line, sizeof(line), (const uint8_t *)header->data,
	    (size_t)header->size);
	printf("%s\n", line);
}

/* Counts the reasons the test waits for; the others are ignored. */
static void
noteCompletion(const VCHIQ_COMPLETION_DATA_T *comp)
{
	switch (comp->reason) {
	case VCHIQ_MESSAGE_AVAILABLE:
		printMessage(comp->header);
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
 * ends, and with -v prints the messages.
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
			noteCompletion(&comp[i]);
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
