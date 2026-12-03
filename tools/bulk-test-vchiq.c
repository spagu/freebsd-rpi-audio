/* The connection to /dev/vchiq for bulk-test; see bulk-test-client.h. */

#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "bulk-test-client.h"

#define TEST_VERSION	3	/* VCHIQ_TEST_VER of the vendor test service */
#define MSG_BUFS	4
#define COMPLETIONS	8

struct BulkOptions bulkOpt;

static int fd = -1;
static pthread_t completions;

/* What the completion thread has seen. */
static pthread_mutex_t seenLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t seenCond = PTHREAD_COND_INITIALIZER;
static unsigned messagesSeen;

static void
ignoreAlarm(int sig)
{
	(void)sig;
}

/*
 * The driver delivers messages and closures only to a thread that waits
 * in AWAIT_COMPLETION; this one counts messages and does nothing else.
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
		for (i = 0; i < (int)await.count; i++) {
			if (comp[i].reason != VCHIQ_MESSAGE_AVAILABLE)
				continue;
			pthread_mutex_lock(&seenLock);
			messagesSeen++;
			pthread_cond_broadcast(&seenCond);
			pthread_mutex_unlock(&seenLock);
		}
	}
}

int
vcConnect(const char *device)
{
	struct sigaction sa;

	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = ignoreAlarm;	/* no SA_RESTART: ioctl returns EINTR */
	sigaction(SIGALRM, &sa, NULL);
	fd = open(device, O_RDWR);
	if (fd < 0 || ioctl(fd, VCHIQ_IOC_CONNECT, NULL) < 0)
		return (-1);
	pthread_create(&completions, NULL, completionThread, NULL);
	return (0);
}

void
vcDisconnect(void)
{
	ioctl(fd, VCHIQ_IOC_SHUTDOWN, NULL);
	pthread_join(completions, NULL);
	close(fd);
}

/* Waits until a message has been seen after "before"; 0 when it came. */
static int
waitMessage(unsigned before)
{
	struct timespec until;
	int rc = 0;

	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += bulkOpt.timeoutSec;
	pthread_mutex_lock(&seenLock);
	while (messagesSeen == before && rc == 0)
		rc = pthread_cond_timedwait(&seenCond, &seenLock, &until);
	pthread_mutex_unlock(&seenLock);
	return (rc);
}

unsigned
vcOpenService(void)
{
	VCHIQ_CREATE_SERVICE_T args;

	memset(&args, 0, sizeof(args));
	args.params.fourcc = bulkFourcc(bulkOpt.fourcc);
	args.params.version = args.params.version_min = TEST_VERSION;
	args.is_open = 1;
	args.handle = VCHIQ_INVALID_HANDLE;
	if (ioctl(fd, VCHIQ_IOC_CREATE_SERVICE, &args) < 0) {
		printf("open service %s: %s\n", bulkOpt.fourcc, strerror(errno));
		return (NO_HANDLE);
	}
	return (args.handle);
}

int
vcConfigure(unsigned handle, size_t blocksize)
{
	struct BulkEchoConfig cfg;
	VCHIQ_ELEMENT_T element = { &cfg, sizeof(cfg) };
	VCHIQ_QUEUE_MESSAGE_T msg = { handle, 1, &element };
	unsigned before;

	bulkMakeConfig(&cfg, blocksize, bulkOpt.txOnly);
	pthread_mutex_lock(&seenLock);
	before = messagesSeen;
	pthread_mutex_unlock(&seenLock);
	if (ioctl(fd, VCHIQ_IOC_QUEUE_MESSAGE, &msg) < 0) {
		printf("config message: %s\n", strerror(errno));
		return (-1);
	}
	if (waitMessage(before) != 0) {
		printf("no reply to the config message in %u s\n",
		    bulkOpt.timeoutSec);
		return (-1);
	}
	return (0);
}

void
vcCloseService(unsigned handle)
{
	/*
	 * The command has no size (_IO), so the handle is the argument
	 * itself: sys_ioctl hands the driver the address of that value.
	 */
	ioctl(fd, VCHIQ_IOC_CLOSE_SERVICE, (void *)(uintptr_t)handle);
}

int
vcBulk(unsigned handle, unsigned long cmd, uint8_t *data, size_t size)
{
	VCHIQ_QUEUE_BULK_TRANSFER_T args;
	int rc;

	memset(&args, 0, sizeof(args));
	args.handle = handle;
	args.data = data;
	args.size = (unsigned)size;
	args.mode = VCHIQ_BULK_MODE_BLOCKING;
	alarm(bulkOpt.timeoutSec);
	rc = ioctl(fd, cmd, &args);
	alarm(0);
	return (rc < 0 ? errno : 0);
}
