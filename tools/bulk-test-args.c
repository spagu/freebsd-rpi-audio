/* Command line of bulk-test; see bulk-test-lib.h. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bulk-test-lib.h"


void
bulkDefaults(struct BulkOptions *o)
{
	memset(o, 0, sizeof(*o));
	o->mode = BULK_MODE_RUN;
	o->profile = BULK_PROFILE_QUICK;
	strcpy(o->fourcc, "echo");
	strcpy(o->device, "/dev/vchiq");
	o->repeat = 1;
	o->rounds = BULK_ABORT_ROUNDS;
	o->timeoutSec = BULK_TIMEOUT_DEFAULT;
	o->maxSize = BULK_MAX_SIZE;
}

static int
fail(char *err, size_t errLen, const char *what, const char *arg)
{
	snprintf(err, errLen, "%s: %s", what, arg);
	return (-1);
}

/* Parses a positive decimal number; 0 on error. */
static unsigned long
number(const char *s)
{
	char *end;
	unsigned long v;

	if (*s < '0' || *s > '9')
		return (0);
	v = strtoul(s, &end, 10);
	return (*end == '\0' ? v : 0);
}

/* Applies one option that takes a text value. */
static int
setText(struct BulkOptions *o, char opt, const char *v, char *err,
    size_t errLen)
{
	if (opt == 'm') {
		if (strcmp(v, "run") == 0)
			o->mode = BULK_MODE_RUN;
		else if (strcmp(v, "abort") == 0)
			o->mode = BULK_MODE_ABORT;
		else if (strcmp(v, "probe") == 0)
			o->mode = BULK_MODE_PROBE;
		else
			return (fail(err, errLen, "unknown mode", v));
	} else if (opt == 'p') {
		if (strcmp(v, "quick") == 0)
			o->profile = BULK_PROFILE_QUICK;
		else if (strcmp(v, "full") == 0)
			o->profile = BULK_PROFILE_FULL;
		else if (strcmp(v, "aligned") == 0)
			o->profile = BULK_PROFILE_ALIGNED;
		else
			return (fail(err, errLen, "unknown profile", v));
	} else if (opt == 's') {
		if (strlen(v) != 4)
			return (fail(err, errLen,
			    "service name is not four characters", v));
		strcpy(o->fourcc, v);
	} else {
		if (strlen(v) >= sizeof(o->device))
			return (fail(err, errLen, "device path too long", v));
		strcpy(o->device, v);
	}
	return (0);
}

/* Applies one option that takes a number. */
static int
setNumber(struct BulkOptions *o, char opt, const char *v, char *err,
    size_t errLen)
{
	unsigned long n = number(v);

	if (n == 0)
		return (fail(err, errLen, "not a positive number", v));
	if (opt == 'r')
		o->repeat = (unsigned)n;
	else if (opt == 'a')
		o->rounds = (unsigned)n;
	else if (opt == 't')
		o->timeoutSec = (unsigned)n;
	else
		o->maxSize = n > BULK_MAX_SIZE ? BULK_MAX_SIZE : (size_t)n;
	return (0);
}

/* Applies -o: a start offset inside a page; zero is allowed. */
static int
setOffset(struct BulkOptions *o, const char *v, char *err, size_t errLen)
{
	char *end;
	unsigned long n;

	if (*v < '0' || *v > '9')
		return (fail(err, errLen, "not a number", v));
	n = strtoul(v, &end, 10);
	if (*end != '\0')
		return (fail(err, errLen, "not a number", v));
	if (n >= BULK_PAGE)
		return (fail(err, errLen, "offset is not below a page", v));
	o->hasOffset = 1;
	o->offset = (size_t)n;
	return (0);
}

int
bulkParseArgs(int argc, char **argv, struct BulkOptions *o, char *err,
    size_t errLen)
{
	int i, rc;

	bulkDefaults(o);
	for (i = 1; i < argc; i++) {
		const char *a = argv[i];

		if (a[0] != '-' || a[1] == '\0' || a[2] != '\0')
			return (fail(err, errLen, "bad argument", a));
		if (a[1] == 'x') {
			o->txOnly = 1;
		} else if (a[1] == 'v') {
			o->verbose = 1;
		} else if (a[1] == 'V') {
			o->verify = 1;
		} else if (strchr("mpsdratMo", a[1]) != NULL) {
			if (i + 1 >= argc)
				return (fail(err, errLen, "missing value for",
				    a));
			if (strchr("mpsd", a[1]) != NULL)
				rc = setText(o, a[1], argv[i + 1], err, errLen);
			else if (a[1] == 'o')
				rc = setOffset(o, argv[i + 1], err, errLen);
			else
				rc = setNumber(o, a[1], argv[i + 1], err,
				    errLen);
			if (rc != 0)
				return (-1);
			i++;
		} else {
			return (fail(err, errLen, "unknown option", a));
		}
	}
	if (o->profile == BULK_PROFILE_ALIGNED && o->hasOffset &&
	    o->offset % BULK_ALIGN != 0)
		return (fail(err, errLen,
		    "the aligned profile needs a multiple of 64 for", "-o"));
	return (0);
}
