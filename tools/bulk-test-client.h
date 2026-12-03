/*
 * The /dev/vchiq side of bulk-test: the connection and its completion
 * thread (bulk-test-vchiq.c), the receive buffer and the run and probe
 * modes (bulk-test-run.c), and the abort mode (bulk-test-abort.c).
 * FreeBSD only; the parts that need no device are in bulk-test-lib.h.
 */

#ifndef BULK_TEST_CLIENT_H
#define BULK_TEST_CLIENT_H

#ifndef __FreeBSD__
#error "bulk-test talks to /dev/vchiq and builds only on FreeBSD"
#endif

#include <sys/ioctl.h>	/* _IOWR in vchiq_ioctl.h */

#include <stddef.h>
#include <stdint.h>

#include "interface/vchiq_arm/vchiq_if.h"
#include "interface/vchiq_arm/vchiq_ioctl.h"
#include "bulk-test-lib.h"

#define NO_HANDLE	((unsigned)VCHIQ_INVALID_HANDLE)

/* The options of this run; set once by main. */
extern struct BulkOptions bulkOpt;

/* A page-aligned buffer with guard bytes; data starts at the case offset. */
struct Buffer {
	uint8_t *base;
	uint8_t *data;
	size_t span;
};

/* Opens the device, connects, starts the completion thread; -1 on error
 * with errno set. */
int vcConnect(const char *device);

/* Shuts the connection down and joins the completion thread. */
void vcDisconnect(void);

/* Opens the service; returns its handle or NO_HANDLE. */
unsigned vcOpenService(void);

/* Sends the configuration message and waits for the reply; 0 on success. */
int vcConfigure(unsigned handle, size_t blocksize);

void vcCloseService(unsigned handle);

/* One blocking bulk transfer, ended by an alarm after bulkOpt.timeoutSec
 * seconds; returns 0 or an errno value. */
int vcBulk(unsigned handle, unsigned long cmd, uint8_t *data, size_t size);

/* Allocates the buffer for a case with canary bytes around it; -1 when
 * out of memory. */
int bulkBufferAlloc(struct Buffer *b, const struct BulkCase *c);

/* The three modes; each prints its lines and returns the exit status. */
int bulkModeRun(void);
int bulkModeProbe(void);
int bulkModeAbort(void);

#endif
