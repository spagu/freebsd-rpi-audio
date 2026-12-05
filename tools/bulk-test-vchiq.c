/* The connection to /dev/vchiq for bulk-test; see bulk-test-client.h. */

#include <sys/ioctl.h>

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "bulk-test-client.h"

#define TEST_VERSION	3	/* VCHIQ_TEST_VER of the vendor test service */

struct BulkOptions bulkOpt;

static int fd = -1;

/*
 * Set when the firmware did not answer in time.  The driver waits for the
 * firmware's reply to a close with no limit (and without a signal for the
 * wait of the device close at exit), so a service that may still be in use
 * by the firmware is left open and the run stops.
 */
static int stuck;

static void
ignoreAlarm(int sig)
{
	(void)sig;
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
	vcCompletionStart(fd);
	return (0);
}

int
vcStuck(void)
{
	return (stuck);
}

void
vcDisconnect(void)
{
	/* The shutdown would wait for the services that are still open. */
	if (stuck)
		return;
	ioctl(fd, VCHIQ_IOC_SHUTDOWN, NULL);
	vcCompletionJoin();
	close(fd);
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
	struct BulkMark mark;

	bulkMakeConfig(&cfg, blocksize, bulkOpt.txOnly, bulkOpt.verify);
	bulkWaitMark(&bulkSeen, &mark);
	if (ioctl(fd, VCHIQ_IOC_QUEUE_MESSAGE, &msg) < 0) {
		printf("config message: %s\n", strerror(errno));
		return (-1);
	}
	if (bulkWaitMessage(&bulkSeen, &mark, bulkOpt.timeoutSec) != 0) {
		printf("no reply to the config message in %u s\n",
		    bulkOpt.timeoutSec);
		stuck = 1;
		return (-1);
	}
	return (0);
}

void
vcCloseService(unsigned handle)
{
	int rc;

	/*
	 * The command has no size (_IO), so the handle is the argument
	 * itself: sys_ioctl hands the driver the address of that value.
	 * The driver waits for the firmware to answer the close; the alarm
	 * ends that wait when it does not.
	 */
	alarm(bulkOpt.timeoutSec);
	rc = ioctl(fd, VCHIQ_IOC_CLOSE_SERVICE, (void *)(uintptr_t)handle);
	alarm(0);
	if (rc < 0 && errno == EINTR) {
		printf("close of the service not answered in %u s\n",
		    bulkOpt.timeoutSec);
		stuck = 1;
	}
}

int
vcBulk(unsigned handle, unsigned long cmd, uint8_t *data, size_t size)
{
	VCHIQ_QUEUE_BULK_TRANSFER_T args;
	struct BulkMark mark;
	int rc;

	/*
	 * Callback mode: the ioctl only queues the transfer, and its end
	 * arrives as a completion that the wait below limits.  The blocking
	 * mode waits inside the driver, where the signal of an alarm does
	 * not end the wait for good.
	 */
	memset(&args, 0, sizeof(args));
	args.handle = handle;
	args.data = data;
	args.size = (unsigned)size;
	args.userdata = &bulkSeen;
	args.mode = VCHIQ_BULK_MODE_CALLBACK;
	bulkWaitMark(&bulkSeen, &mark);
	alarm(bulkOpt.timeoutSec);
	rc = ioctl(fd, cmd, &args);
	alarm(0);
	if (rc < 0)
		return (errno);
	rc = bulkWaitEnded(&bulkSeen, &mark, bulkOpt.timeoutSec);
	if (rc == ETIMEDOUT)
		stuck = 1;
	return (rc);
}
