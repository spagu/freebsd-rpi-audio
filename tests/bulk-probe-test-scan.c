/*
 * Host test of the RAM search helpers of bulk_debug 3 (bulk_probe_needle()
 * and bulk_probe_match()); included by bulk-probe-test.c, which holds the
 * helpers and check().
 */

/* An echo of len bytes: byte i is base + i, every byte known. */
static void
makeEcho(uint8_t *echo, uint8_t *known, unsigned int len, uint8_t base)
{
	unsigned int i;

	for (i = 0; i < len; i++)
		echo[i] = (uint8_t)(base + i);
	memset(known, 1, len);
}

/* The parts of an echo by page. */
static void
testNeedle(void)
{
	struct bulk_probe_needle n;
	uint8_t echo[BULK_PROBE_ECHO_MAX], known[BULK_PROBE_ECHO_MAX];

	makeEcho(echo, known, 61, 7);
	bulk_probe_needle(echo, known, 3, 61, 0, &n);
	check("needle: 61 bytes at offset 3 lie in page 0", n.at == 0 &&
	    n.len == 61 && n.offset == 3 && n.known == 61 && n.varied);
	bulk_probe_needle(echo, known, 3, 61, 1, &n);
	check("needle: and none in page 1", n.len == 0 && n.known == 0);
	bulk_probe_needle(echo, known, 4093, 61, 0, &n);
	check("needle: at offset 4093 page 0 holds 3 bytes", n.at == 0 &&
	    n.len == 3 && n.offset == 4093 && n.known == 3 && n.varied);
	bulk_probe_needle(echo, known, 4093, 61, 1, &n);
	check("needle: and page 1 the other 58 at offset 0", n.at == 3 &&
	    n.len == 58 && n.offset == 0 && n.known == 58 && n.varied);
	memset(known + 10, 0, 40);
	bulk_probe_needle(echo, known, 0, 61, 0, &n);
	check("needle: unknown bytes are not counted", n.len == 61 &&
	    n.known == 21 && n.varied);
	memset(echo, 0, 61);
	memset(known, 1, 61);
	echo[20] = 9;
	known[20] = 0;
	bulk_probe_needle(echo, known, 0, 61, 0, &n);
	check("needle: zeros are not varied, an unknown byte aside",
	    n.known == 60 && !n.varied);
	echo[60] = 1;
	bulk_probe_needle(echo, known, 0, 61, 0, &n);
	check("needle: one other byte at the end makes it varied", n.varied);
	bulk_probe_needle(echo, known, 0, 1, 0, &n);
	check("needle: 1 byte is known and not varied", n.len == 1 &&
	    n.known == 1 && !n.varied);
}

/* A page is found by the known bytes at the offset of the needle. */
static void
testMatch(void)
{
	static uint8_t ram[3 * PAGE_SIZE];
	struct bulk_probe_needle n;
	uint8_t echo[BULK_PROBE_ECHO_MAX], known[BULK_PROBE_ECHO_MAX];
	unsigned int hits, p, where;

	makeEcho(echo, known, 61, 0x40);
	memcpy(ram + PAGE_SIZE + 63, echo, 61);
	bulk_probe_needle(echo, known, 63, 61, 0, &n);
	for (hits = 0, where = 0, p = 0; p < 3; p++)
		if (bulk_probe_match(ram + p * PAGE_SIZE + n.offset, echo,
		    known, &n)) {
			hits++;
			where = p;
		}
	check("match: 1 of 3 pages holds the echo, the right one",
	    hits == 1 && where == 1);
	ram[PAGE_SIZE + 63 + 30] ^= 0xff;
	check("match: one changed byte is no match",
	    !bulk_probe_match(ram + PAGE_SIZE + 63, echo, known, &n));
	known[30] = 0;
	check("match: unless that byte is not known",
	    bulk_probe_match(ram + PAGE_SIZE + 63, echo, known, &n));
	check("match: one byte off is no match",
	    !bulk_probe_match(ram + PAGE_SIZE + 64, echo, known, &n));

	/* Across a page end: 3 bytes in one page, 58 in the next. */
	makeEcho(echo, known, 61, 0x80);
	memcpy(ram + 2 * PAGE_SIZE, echo + 3, 58);
	bulk_probe_needle(echo, known, 4093, 61, 1, &n);
	check("match: the second page part at offset 0",
	    bulk_probe_match(ram + 2 * PAGE_SIZE + n.offset, echo, known,
	    &n) && !bulk_probe_match(ram + n.offset, echo, known, &n));
}
