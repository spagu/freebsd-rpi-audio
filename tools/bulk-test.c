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
 *   bulk-test [-m run|abort|probe] [-p quick|full|aligned] [-o offset]
 *             [-s name] [-d device] [-r repeat] [-a rounds] [-t seconds]
 *             [-M maxBytes] [-x] [-V] [-v]
 *
 * run    the table of sizes and offsets of bulk-test-lib.c.  The aligned
 *        profile has only starts and lengths that are multiples of 64, so
 *        a transfer needs no bounce page for a partial cache line; -o sets
 *        one start offset (0 to 4095, a multiple of 64 with aligned) for
 *        every size.
 * probe  only open the service and wait for the reply to the
 *        configuration message.
 * abort  queue a bulk receive that the service never answers, close
 *        the service while it is pending, and check that the blocked
 *        call returns; the driver must free the pages it holds, which
 *        tools/bulk-test.sh checks in the page counters.
 *
 * Source files: this one (main), bulk-test-args.c (command line),
 * bulk-test-lib.c (cases, patterns, tally), bulk-test-wait.c (counters and
 * timed waits), bulk-test-completion.c (completion thread),
 * bulk-test-vchiq.c (the device), bulk-test-run.c (run and probe),
 * bulk-test-abort.c (abort).
 *
 * Build on the board (SYSDIR is the sys/ of the FreeBSD tree):
 *   cc -O2 -Wall -Werror -I$SYSDIR/contrib/vchiq -I$SYSDIR/contrib/vchiq/interface/vchiq_arm \
 *      -o bulk-test bulk-test.c bulk-test-args.c bulk-test-lib.c \
 *      bulk-test-wait.c bulk-test-completion.c bulk-test-vchiq.c \
 *      bulk-test-run.c bulk-test-abort.c -lpthread
 *
 * -t limits every wait for the firmware: the reply to the configuration
 * message, the end of a bulk transfer (queued in callback mode, so the
 * wait is a timed wait here) and the close of a service.  When one of them
 * times out the service is left open, the run stops ("stopped: ...") and
 * the exit status is 1: closing would wait for the firmware without limit.
 *
 * Before every receive the buffer is filled with a poison that differs per
 * run; a failed run whose buffer still holds it prints "receive buffer
 * untouched".
 *
 * -V sets the verify field of the configuration message (what the service
 * does with it is not documented; the client compares the echo anyway).
 * -v prints every message the service sends ("message N bytes: ..").
 *
 * Exit status: 0 every run passed, 1 a run failed, 64 bad arguments,
 * 69 the device could not be used.
 */

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include "bulk-test-client.h"

int
main(int argc, char **argv)
{
	char err[128];
	int rc;

	/* Line buffered: a client stuck in the kernel keeps its lines in a file. */
	setvbuf(stdout, NULL, _IOLBF, 0);
	if (bulkParseArgs(argc, argv, &bulkOpt, err, sizeof(err)) != 0) {
		fprintf(stderr, "bulk-test: %s\n", err);
		return (64);
	}
	if (vcConnect(bulkOpt.device) != 0) {
		fprintf(stderr, "bulk-test: %s: %s\n", bulkOpt.device,
		    strerror(errno));
		return (69);
	}
	if (bulkOpt.mode == BULK_MODE_PROBE)
		rc = bulkModeProbe();
	else if (bulkOpt.mode == BULK_MODE_ABORT)
		rc = bulkModeAbort();
	else
		rc = bulkModeRun();
	vcDisconnect();
	return (rc);
}
