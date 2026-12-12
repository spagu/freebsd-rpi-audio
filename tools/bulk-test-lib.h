/*
 * Kernel-independent parts of bulk-test: command line (bulk-test-args.c),
 * the table of sizes and offsets, test patterns, comparison, and the tally
 * printed as "N of M" (bulk-test-lib.c).  Nothing here touches
 * /dev/vchiq; tools/bulk-test-client.h does that, and
 * tests/bulk-test-test.c tests both .c files on any host.
 */

#ifndef BULK_TEST_LIB_H
#define BULK_TEST_LIB_H

#include <stddef.h>
#include <stdint.h>

#define BULK_PAGE		4096
#define BULK_GUARD		64	/* canary bytes checked around a buffer */
#define BULK_MAX_CASES		256
#define BULK_MAX_SIZE		(16u * 1024 * 1024)	/* limit of the driver */
#define BULK_TIMEOUT_DEFAULT	10	/* seconds per transfer */
#define BULK_ABORT_ROUNDS	5
#define BULK_CANARY		0xc3
#define BULK_ALIGN		64	/* cache line of the aligned profile */
#define BULK_POISON_SALT	0xa5a5a5a5u

enum BulkMode { BULK_MODE_RUN, BULK_MODE_ABORT, BULK_MODE_PROBE };
enum BulkProfile { BULK_PROFILE_QUICK, BULK_PROFILE_FULL, BULK_PROFILE_ALIGNED };

struct BulkOptions {
	enum BulkMode mode;
	enum BulkProfile profile;
	char fourcc[5];		/* service name, four characters */
	char device[64];
	unsigned repeat;	/* times the whole table is run */
	unsigned rounds;	/* abort rounds */
	unsigned timeoutSec;
	size_t maxSize;		/* cases above this size are left out */
	int hasOffset;		/* -o given: one start offset for every size */
	size_t offset;
	int txOnly;		/* no echo: transmit only */
	int verify;		/* ask the service to check what it gets */
	int verbose;
};

/* One transfer: size in bytes, start offset inside its page. */
struct BulkCase {
	size_t size;
	size_t offset;
};

/*
 * The configuration message of the vendor "echo" test service
 * (vchiq_test.h of the vendor userland): ten ints, magic first.
 */
struct BulkEchoConfig {
	int magic;
	int blocksize;
	int iters;
	int verify;
	int echo;
	int alignSize;
	int clientAlign;
	int serverAlign;
	int clientMessageQuota;
	int serverMessageQuota;
};

struct BulkTally {
	unsigned passed;
	unsigned total;
};

/* Fills o with the defaults. */
void bulkDefaults(struct BulkOptions *o);

/*
 * Parses argv (argv[0] is skipped).  Returns 0, or -1 with a message in
 * err.  Options: -m run|abort|probe, -p quick|full|aligned, -s fourcc,
 * -d device, -r repeat, -a rounds, -t seconds, -M maxBytes, -o offset (below
 * a page; zero is allowed; a multiple of 64 with the aligned profile),
 * -x (transmit only), -V (verify field set), -v.
 */
int bulkParseArgs(int argc, char **argv, struct BulkOptions *o,
    char *err, size_t errLen);

/* The service fourcc as VCHIQ_MAKE_FOURCC builds it. */
int bulkFourcc(const char *name);

/* Fills out with the sizes x offsets of the profile (the one offset of -o
 * when given); returns the count.  The aligned profile has only sizes that
 * are multiples of 64 and offsets that are multiples of 64, so a transfer
 * needs no bounce page for a partial cache line. */
size_t bulkBuildCases(const struct BulkOptions *o, struct BulkCase *out,
    size_t cap);

/* Builds the configuration message for one transfer of blocksize bytes;
 * verify goes into the field of that name unchanged. */
void bulkMakeConfig(struct BulkEchoConfig *c, size_t blocksize, int txOnly,
    int verify);

/* "message N bytes: xx xx ..": a message the service sent, at most
 * BULK_MSG_BYTES bytes of it; returns the length like snprintf. */
#define BULK_MSG_BYTES		16
int bulkMessageLine(char *out, size_t n, const uint8_t *data, size_t size);

/* Pattern byte i of the stream with the given seed; depends on i so a
 * shifted or truncated copy differs. */
uint8_t bulkPatternByte(uint32_t seed, size_t i);
void bulkFill(uint8_t *buf, size_t len, uint32_t seed);

/* Fills a receive buffer with the poison of one run: a stream of its own
 * (never the transmit pattern of that seed, and different for every seed), so
 * what a scan of RAM finds in a receive buffer is not an echo left by an
 * earlier run.  bulkPoisonDiff gives the first byte that is not poison, or
 * len when the buffer is untouched. */
void bulkPoisonFill(uint8_t *buf, size_t len, uint32_t seed);
size_t bulkPoisonDiff(const uint8_t *got, size_t len, uint32_t seed);

/* Index of the first byte where got differs from the pattern, or len. */
size_t bulkFirstDiff(const uint8_t *got, size_t len, uint32_t seed);

/* "got xx .., expected xx ..": at most BULK_DIFF_BYTES bytes of got from
 * index at, then the pattern at the same indexes; returns the length like
 * snprintf.  Shows whether a failed echo left the poison, zeros or data. */
#define BULK_DIFF_BYTES		8
int bulkDiffBytes(char *out, size_t n, const uint8_t *got, size_t len,
    size_t at, uint32_t seed);

/* Canary around a receive buffer: set, then find the first damaged byte
 * (index in the checked range) or len. */
void bulkSetCanary(uint8_t *buf, size_t len);
size_t bulkCanaryDiff(const uint8_t *buf, size_t len);

void bulkTallyAdd(struct BulkTally *t, int ok);
/* "label: N of M passed"; returns the length like snprintf. */
int bulkTallyLine(char *out, size_t n, const char *label,
    const struct BulkTally *t);

/* "size=S offset=O"; returns the length like snprintf. */
int bulkCaseName(char *out, size_t n, const struct BulkCase *c);

#endif
