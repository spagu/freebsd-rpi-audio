/*
 * Bulk transfer test client for /dev/vchiq (FreeBSD only).
 *
 * Opens the firmware service named by -s (default "echo", the vendor
 * test service) and sends it a configuration message for one transfer.
 * In run mode the client then transmits a buffer by bulk and receives
 * the echo by bulk, each on a buffer that starts at a chosen offset in
 * its page and has a length that is not a page multiple, and compares
 * what came back with the pattern.  Canary bytes around the receive
 * buffer show writes outside it.  Every run is one line, PASS or FAIL,
 * and the end is "run: N of M passed".
 *
 *   bulk-test [-m run|abort|probe] [-p quick|full] [-s name] [-d device]
 *             [-r repeat] [-a rounds] [-t seconds] [-M maxBytes] [-x] [-v]
 *
 * run    the table of sizes and offsets of bulk-test-lib.c.
 * probe  only open the service and wait for the reply to the
 *        configuration message.
 * abort  queue a bulk receive that the service never answers, close
 *        the service while it is pending, and check that the blocked
 *        call returns; the driver must free the pages it holds, which
 *        tools/bulk-test.sh checks in the page counters.
 *
 * Build on the board (SYSDIR is the sys/ of the FreeBSD tree):
 *   cc -O2 -Wall -Werror -I$SYSDIR/contrib/vchiq -I$SYSDIR/contrib/vchiq/interface/vchiq_arm \
 *      -o bulk-test bulk-test.c bulk-test-lib.c -lpthread
 *
 * Exit status: 0 every run passed, 1 a run failed, 64 bad arguments,
 * 69 the device could not be used.
 */

#ifndef __FreeBSD__
#error "bulk-test talks to /dev/vchiq and builds only on FreeBSD"
#endif

#include <sys/ioctl.h>
#include <sys/mman.h>

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "interface/vchiq_arm/vchiq_if.h"
#include "interface/vchiq_arm/vchiq_ioctl.h"
#include "bulk-test-lib.h"

#define TEST_VERSION	3	/* VCHIQ_TEST_VER of the vendor test service */
#define MSG_BUFS	4
#define COMPLETIONS	8
#define NO_HANDLE	((unsigned)VCHIQ_INVALID_HANDLE)

static int fd = -1;
static struct BulkOptions opt;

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

/* Waits until a message has been seen after "before"; 0 when it came. */
static int
waitMessage(unsigned before)
{
	struct timespec until;
	int rc = 0;

	clock_gettime(CLOCK_REALTIME, &until);
	until.tv_sec += opt.timeoutSec;
	pthread_mutex_lock(&seenLock);
	while (messagesSeen == before && rc == 0)
		rc = pthread_cond_timedwait(&seenCond, &seenLock, &until);
	pthread_mutex_unlock(&seenLock);
	return (rc);
}

/* Opens the service; returns its handle or VCHIQ_INVALID_HANDLE. */
static unsigned
openService(void)
{
	VCHIQ_CREATE_SERVICE_T args;

	memset(&args, 0, sizeof(args));
	args.params.fourcc = bulkFourcc(opt.fourcc);
	args.params.version = args.params.version_min = TEST_VERSION;
	args.is_open = 1;
	args.handle = VCHIQ_INVALID_HANDLE;
	if (ioctl(fd, VCHIQ_IOC_CREATE_SERVICE, &args) < 0) {
		printf("open service %s: %s\n", opt.fourcc, strerror(errno));
		return (NO_HANDLE);
	}
	return (args.handle);
}

/* Sends the configuration message and waits for the reply. */
static int
configure(unsigned handle, size_t blocksize)
{
	struct BulkEchoConfig cfg;
	VCHIQ_ELEMENT_T element = { &cfg, sizeof(cfg) };
	VCHIQ_QUEUE_MESSAGE_T msg = { handle, 1, &element };
	unsigned before;

	bulkMakeConfig(&cfg, blocksize, opt.txOnly);
	pthread_mutex_lock(&seenLock);
	before = messagesSeen;
	pthread_mutex_unlock(&seenLock);
	if (ioctl(fd, VCHIQ_IOC_QUEUE_MESSAGE, &msg) < 0) {
		printf("config message: %s\n", strerror(errno));
		return (-1);
	}
	if (waitMessage(before) != 0) {
		printf("no reply to the config message in %u s\n",
		    opt.timeoutSec);
		return (-1);
	}
	return (0);
}

static void
closeService(unsigned handle)
{
	/*
	 * The command has no size (_IO), so the handle is the argument
	 * itself: sys_ioctl hands the driver the address of that value.
	 */
	ioctl(fd, VCHIQ_IOC_CLOSE_SERVICE, (void *)(uintptr_t)handle);
}

/* One blocking bulk transfer; alarm() ends a call the service never ends. */
static int
bulk(unsigned handle, unsigned long cmd, uint8_t *data, size_t size)
{
	VCHIQ_QUEUE_BULK_TRANSFER_T args;
	int rc;

	memset(&args, 0, sizeof(args));
	args.handle = handle;
	args.data = data;
	args.size = (unsigned)size;
	args.mode = VCHIQ_BULK_MODE_BLOCKING;
	alarm(opt.timeoutSec);
	rc = ioctl(fd, cmd, &args);
	alarm(0);
	return (rc < 0 ? errno : 0);
}

/* A page-aligned buffer with guard bytes; data starts at c->offset. */
struct Buffer {
	uint8_t *base;
	uint8_t *data;
	size_t span;
};

static int
bufferAlloc(struct Buffer *b, const struct BulkCase *c)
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

	if (bufferAlloc(&tx, c) != 0 || bufferAlloc(&rx, c) != 0) {
		printf("out of memory\n");
		return (0);
	}
	bulkFill(tx.data, c->size, seed);
	memset(rx.data, BULK_POISON, c->size);
	handle = openService();
	if (handle != NO_HANDLE) {
		if (configure(handle, c->size) != 0)
			what = "configuration failed";
		else if ((err = bulk(handle, VCHIQ_IOC_QUEUE_BULK_TRANSMIT,
		    tx.data, c->size)) != 0)
			what = strerror(err);
		else if (opt.txOnly)
			ok = 1;
		else if ((err = bulk(handle, VCHIQ_IOC_QUEUE_BULK_RECEIVE,
		    rx.data, c->size)) != 0)
			what = strerror(err);
		else if ((what = checkReceive(&rx, c, seed, &at)) == NULL)
			ok = 1;
		closeService(handle);
	} else {
		what = "service not opened";
	}
	if (!ok)
		printf("  %s %zu\n", what, at);
	free(tx.base);
	free(rx.base);
	return (ok);
}

static int
modeRun(void)
{
	struct BulkCase cases[BULK_MAX_CASES];
	struct BulkTally tally = { 0, 0 };
	char name[64], line[96];
	size_t n, i;
	unsigned r;
	int ok;

	n = bulkBuildCases(&opt, cases, BULK_MAX_CASES);
	for (r = 0; r < opt.repeat; r++) {
		for (i = 0; i < n; i++) {
			bulkCaseName(name, sizeof(name), &cases[i]);
			printf("RUN  %s\n", name);
			ok = runCase(&cases[i], (uint32_t)(r * n + i + 1));
			bulkTallyAdd(&tally, ok);
			printf("%s %s\n", ok ? "PASS" : "FAIL", name);
		}
	}
	bulkTallyLine(line, sizeof(line), "run", &tally);
	puts(line);
	return (tally.passed == tally.total ? 0 : 1);
}

static int
modeProbe(void)
{
	struct BulkTally tally = { 0, 0 };
	char line[96];
	unsigned handle;
	int ok = 0;

	handle = openService();
	if (handle != NO_HANDLE) {
		ok = configure(handle, BULK_PAGE) == 0;
		closeService(handle);
	}
	bulkTallyAdd(&tally, ok);
	bulkTallyLine(line, sizeof(line), "probe", &tally);
	puts(line);
	return (ok ? 0 : 1);
}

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

	p->result = bulk(p->handle, VCHIQ_IOC_QUEUE_BULK_RECEIVE, p->data,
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

	if (bufferAlloc(&rx, &c) != 0)
		return (0);
	handle = openService();
	if (handle == NO_HANDLE || configure(handle, c.size) != 0)
		goto out;
	p.handle = handle;
	p.data = rx.data;
	p.size = c.size;
	p.done = 0;
	p.result = 0;
	/* The receive is not alarm-limited: it ends only when the close
	 * aborts it, and this thread then reports. */
	pthread_create(&thread, NULL, pendingThread, &p);
	for (i = 0; i < 10; i++)
		nanosleep(&tenth, NULL);
	closeService(handle);
	for (i = 0; i < opt.timeoutSec * 10 && !p.done; i++)
		nanosleep(&tenth, NULL);
	if (!p.done)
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

static int
modeAbort(void)
{
	struct BulkTally tally = { 0, 0 };
	char line[96];
	unsigned i;
	int ok;

	for (i = 1; i <= opt.rounds; i++) {
		printf("RUN  abort %u\n", i);
		ok = abortRound();
		bulkTallyAdd(&tally, ok);
		printf("%s abort %u\n", ok ? "PASS" : "FAIL", i);
	}
	bulkTallyLine(line, sizeof(line), "abort", &tally);
	puts(line);
	return (tally.passed == tally.total ? 0 : 1);
}

int
main(int argc, char **argv)
{
	struct sigaction sa;
	pthread_t completions;
	char err[128];
	int rc;

	if (bulkParseArgs(argc, argv, &opt, err, sizeof(err)) != 0) {
		fprintf(stderr, "bulk-test: %s\n", err);
		return (64);
	}
	memset(&sa, 0, sizeof(sa));
	sa.sa_handler = ignoreAlarm;	/* no SA_RESTART: ioctl returns EINTR */
	sigaction(SIGALRM, &sa, NULL);
	fd = open(opt.device, O_RDWR);
	if (fd < 0 || ioctl(fd, VCHIQ_IOC_CONNECT, NULL) < 0) {
		fprintf(stderr, "bulk-test: %s: %s\n", opt.device,
		    strerror(errno));
		return (69);
	}
	pthread_create(&completions, NULL, completionThread, NULL);
	if (opt.mode == BULK_MODE_PROBE)
		rc = modeProbe();
	else if (opt.mode == BULK_MODE_ABORT)
		rc = modeAbort();
	else
		rc = modeRun();
	ioctl(fd, VCHIQ_IOC_SHUTDOWN, NULL);
	pthread_join(completions, NULL);
	close(fd);
	return (rc);
}
