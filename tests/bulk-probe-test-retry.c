/*
 * Host test of bulk_probe_retry(), the bounded tries of the probe block,
 * and of bulk_debug_after(), the value a write of hw.vchiq.bulk_debug
 * leaves; included by bulk-probe-test.c, which holds the helpers and check().
 */

/* A take() that fails failures times, then returns a block. */
static struct {
	unsigned int	calls;
	unsigned int	failures;
	unsigned int	waits;
} retryState;

static char retryBlock;

static void *
retryTake(void *arg)
{
	char *marker = arg;

	retryState.calls++;
	*marker = 'x';
	return (retryState.calls > retryState.failures ? &retryBlock : NULL);
}

static void
retryWait(void)
{
	retryState.waits++;
}

/* Runs the retry with a take() that fails failures times. */
static void *
retryRun(unsigned int failures, unsigned int tries, void (*wait)(void))
{
	char marker = 0;
	void *p;

	memset(&retryState, 0, sizeof(retryState));
	retryState.failures = failures;
	p = bulk_probe_retry(retryTake, &marker, tries, wait);
	check("retry passes arg to take", marker == 'x' || tries == 0);
	return (p);
}

static void
testRetry(void)
{
	void *p;

	p = retryRun(0, 10, retryWait);
	check("retry: first try ok, one call, no wait",
	    p == &retryBlock && retryState.calls == 1 && retryState.waits == 0);
	p = retryRun(3, 10, retryWait);
	check("retry: ok on the 4th try, 4 calls, 3 waits",
	    p == &retryBlock && retryState.calls == 4 && retryState.waits == 3);
	p = retryRun(100, 10, retryWait);
	check("retry: never ok, 10 calls and 9 waits, NULL",
	    p == NULL && retryState.calls == 10 && retryState.waits == 9);
	p = retryRun(100, 1, NULL);
	check("retry: one try, no wait function, NULL",
	    p == NULL && retryState.calls == 1 && retryState.waits == 0);
	p = retryRun(2, 5, NULL);
	check("retry: tries without wait function still repeat",
	    p == &retryBlock && retryState.calls == 3);
	p = retryRun(0, 0, retryWait);
	check("retry: 0 tries never calls take",
	    p == NULL && retryState.calls == 0);
}

static void
testDebugAfter(void)
{
	check("debug after: a refused 3 keeps 0",
	    bulk_debug_after(0, 3, 12) == 0);
	check("debug after: a refused 3 keeps 2",
	    bulk_debug_after(2, 3, 12) == 2);
	check("debug after: a refused 3 over 3 stays 3",
	    bulk_debug_after(3, 3, 12) == 3);
	check("debug after: a taken 3 is set",
	    bulk_debug_after(0, 3, 0) == 3);
	check("debug after: 0 over 3 is set",
	    bulk_debug_after(3, 0, 0) == 0);
	check("debug after: any error keeps the old value",
	    bulk_debug_after(1, 2, 22) == 1);
}
