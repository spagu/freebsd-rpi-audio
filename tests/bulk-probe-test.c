/*
 * Host test of the bulk_debug 3 probe helpers of patches/0004 (the code
 * between "bulk probe helpers: begin" and "end" in vchiq_2835_arm.c).
 * tests/bulk-probe-test.sh takes that code out of the patch into
 * bulk-probe-helpers.c and builds this file with it.  Prints PASS/FAIL per
 * check and "N of M passed"; exits non-zero if a check failed.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* What the kernel headers give the helpers on arm64. */
#define	PAGE_SHIFT	12
#define	PAGE_SIZE	(1 << PAGE_SHIFT)
#define	PAGE_MASK	(PAGE_SIZE - 1)
#define	MIN(a, b)	(((a) < (b)) ? (a) : (b))
#define	MAX(a, b)	(((a) > (b)) ? (a) : (b))

#include "bulk-probe-helpers.c"

#define	LINE		64		/* g_cache_line_size on both boards */
#define	POISON		0xa5		/* BULK_DEBUG_FRAG_POISON */
#define	BLOCK_PA	0x4000000u	/* default hw.vchiq.bulk_probe_floor */
#define	BLOCK_PAGES	4

static unsigned int total, passed;
static uint32_t block[BLOCK_PAGES * PAGE_SIZE / 4];

static void
check(const char *what, int ok)
{
	total++;
	if (ok)
		passed++;
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}

/* The fill byte at a, read from the host copy of the block. */
static uint8_t
blockByte(uint32_t a)
{
	return (((const uint8_t *)block)[a - BLOCK_PA]);
}

/*
 * The fragment buffer a receive of len bytes at page offset off leaves,
 * when the firmware echoes len bytes it read at address readAt of the
 * block (or the byte value fixed when readAt is 0).
 */
static void
makeFrag(uint8_t *frag, unsigned int off, unsigned int len, uint32_t readAt,
    int fixed)
{
	uint8_t echo[BULK_PROBE_ECHO_MAX];
	unsigned int head, i, tail;

	for (i = 0; i < len; i++)
		echo[i] = readAt != 0 ? blockByte(readAt + i) : (uint8_t)fixed;
	memset(frag, POISON, 2 * LINE);
	bulk_frag_split(off, len, LINE, &head, &tail);
	memcpy(frag, echo, head);
	memcpy(frag + LINE, echo + len - tail, tail);
}

/* Fragment buffer -> echo -> decode, as bulk_probe_rx() does it. */
static void
decode(const uint8_t *frag, unsigned int off, unsigned int len, uint32_t means,
    struct bulk_probe_decode *d)
{
	uint8_t echo[BULK_PROBE_ECHO_MAX], known[BULK_PROBE_ECHO_MAX];

	bulk_probe_echo(frag, off, len, LINE, echo, known);
	bulk_probe_decode(echo, known, len, means, d);
}

static void
testSplit(void)
{
	static const struct {
		unsigned int off, len, head, tail;
	} c[] = {
		{ 0, 61, 0, 61 }, { 3, 61, 61, 0 }, { 63, 61, 1, 60 },
		{ 4093, 61, 3, 58 }, { 0, 1, 0, 1 }, { 3, 1, 1, 0 },
		{ 4093, 1, 1, 0 }, { 0, 64, 0, 0 }, { 63, 64, 1, 63 },
		{ 0, 128, 0, 0 },
	};
	unsigned int head, i, tail;
	char what[96];

	for (i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
		bulk_frag_split(c[i].off, c[i].len, LINE, &head, &tail);
		snprintf(what, sizeof(what), "split offset %u length %u: "
		    "head %u tail %u", c[i].off, c[i].len, c[i].head, c[i].tail);
		check(what, head == c[i].head && tail == c[i].tail);
	}
}

static void
testFill(void)
{
	unsigned int i, ok;

	bulk_probe_fill(block, BLOCK_PA, sizeof(block) / 4);
	check("fill: first word holds its address", block[0] == BLOCK_PA);
	check("fill: last word holds its address",
	    block[sizeof(block) / 4 - 1] == BLOCK_PA + sizeof(block) - 4);
	for (ok = 1, i = 0; i < sizeof(block); i++)
		if (bulk_probe_fill_byte(BLOCK_PA + i) != blockByte(BLOCK_PA + i))
			ok = 0;
	check("fill byte equals the block in every byte", ok);
	check("fill byte 1 of 0x12345678 is 0x56",
	    bulk_probe_fill_byte(0x12345679) == 0x56);
}

static void
testEntries(void)
{
	uint32_t a[5000], bus0 = 0xc0000000u | BLOCK_PA;
	unsigned int n;

	n = bulk_probe_entries(bus0, 16, 2, -1, 1, 0, a);
	check("entries: 1 page, natural count", n == 1 &&
	    a[0] == bus0 + 2 * PAGE_SIZE);
	n = bulk_probe_entries(bus0, 16, 2, -1, 2, 0, a);
	check("entries: 2 pages, natural count", n == 1 &&
	    a[0] == bus0 + 2 * PAGE_SIZE + 1);
	n = bulk_probe_entries(bus0, 16, 2, 0, 2, 0, a);
	check("entries: 2 pages, count 0", n == 2 &&
	    a[0] == bus0 + 2 * PAGE_SIZE &&
	    a[1] == bus0 + 3 * PAGE_SIZE);
	n = bulk_probe_entries(bus0, 16, 0, 5, 1, 0, a);
	check("entries: 1 page, count 5", n == 1 && a[0] == bus0 + 5);
	n = bulk_probe_entries(bus0, 16, 10, 5, 1, 0, a);
	check("entries: count 5 up to the last page", n == 1 &&
	    a[0] == bus0 + 10 * PAGE_SIZE + 5);
	check("entries: count 5 past the last page refused",
	    bulk_probe_entries(bus0, 16, 11, 5, 1, 0, a) == 0);
	check("entries: page past the block refused",
	    bulk_probe_entries(bus0, 16, 16, -1, 1, 0, a) == 0);
	check("entries: 2 pages on the last page refused",
	    bulk_probe_entries(bus0, 16, 15, -1, 2, 0, a) == 0);
	check("entries: count -2 refused",
	    bulk_probe_entries(bus0, 16, 0, -2, 1, 0, a) == 0);
	check("entries: count 4096 refused",
	    bulk_probe_entries(bus0, 16, 0, 4096, 1, 0, a) == 0);
	check("entries: no page refused",
	    bulk_probe_entries(bus0, 16, 0, -1, 0, 0, a) == 0);
	n = bulk_probe_entries(bus0, 8192, 1, 4095, 1, 0, a);
	check("entries: count 4095", n == 1 &&
	    a[0] == bus0 + PAGE_SIZE + 4095);
	n = bulk_probe_entries(bus0, 8192, 0, -1, 5000, 0, a);
	check("entries: 5000 pages in runs of 4096 and 904", n == 2 &&
	    a[0] == bus0 + 4095 &&
	    a[1] == bus0 + 4096 * PAGE_SIZE + 903);
}

/* Form 1: top two bits, page number above the low 8 bits, count in them. */
static void
testEntriesForm1(void)
{
	uint32_t a[600], bus0 = 0x40000000u | 0x8000000u;
	uint64_t phys;
	unsigned int n, pages;

	n = bulk_probe_entries(bus0, 16384, 0, -1, 1, 1, a);
	check("form 1: block at 0x8000000 behind bit 30 gives 0x40800000",
	    n == 1 && a[0] == 0x40800000u);
	n = bulk_probe_entries(0xc8000000u, 16384, 1, -1, 2, 1, a);
	check("form 1: page 1, 2 pages, both top bits", n == 1 &&
	    a[0] == 0xc0800101u);
	n = bulk_probe_entries(0x08000000u, 16384, 0, 0, 2, 1, a);
	check("form 1: count 0, 2 pages, no top bit", n == 2 &&
	    a[0] == 0x00800000u && a[1] == 0x00800100u);
	n = bulk_probe_entries(0x88000000u, 16384, 3, 255, 1, 1, a);
	check("form 1: count 255, bit 31", n == 1 && a[0] == 0x808003ffu);
	check("form 1: count 256 refused",
	    bulk_probe_entries(bus0, 16384, 0, 256, 1, 1, a) == 0);
	n = bulk_probe_entries(bus0, 16384, 0, -1, 600, 1, a);
	check("form 1: 600 pages in runs of 256, 256 and 88", n == 3 &&
	    a[0] == 0x408000ffu && a[1] == 0x408100ffu &&
	    a[2] == 0x40820057u);
	check("form 2 refused",
	    bulk_probe_entries(bus0, 16384, 0, -1, 1, 2, a) == 0);
	check("form -1 refused",
	    bulk_probe_entries(bus0, 16384, 0, -1, 1, -1, a) == 0);
	phys = bulk_probe_entry_page(0xc0800101u, 1, &pages);
	check("form 1: entry 0xc0800101 names 2 pages at 0x8001000",
	    phys == 0x8001000u && pages == 2);
	phys = bulk_probe_entry_page(0x7fffffffu, 1, &pages);
	check("form 1: the page number takes 22 bits",
	    phys == 0x3fffff000ull && pages == 256);
	phys = bulk_probe_entry_page(0xc8001005u, 0, &pages);
	check("form 0: entry 0xc8001005 names 6 pages at 0x8001000",
	    phys == 0x8001000u && pages == 6);
}

/* A receive whose echo is what the entry means passes. */
static void
testDecodeRight(void)
{
	static const unsigned int offs[] = { 0, 3, 63, 4093 };
	struct bulk_probe_decode d;
	uint8_t frag[2 * LINE];
	uint32_t means;
	unsigned int i;
	char what[96];

	for (i = 0; i < 4; i++) {
		means = BLOCK_PA + PAGE_SIZE + offs[i];
		makeFrag(frag, offs[i], 61, means, 0);
		decode(frag, offs[i], 61, means, &d);
		snprintf(what, sizeof(what), "decode offset %u: read is what "
		    "the entry means, all words and bytes agree", offs[i]);
		check(what, d.found && d.read == means && d.agree == d.words &&
		    d.words >= 13 && d.same == d.known && d.known >= 58);
	}
}

/* An echo read elsewhere in the block names that address. */
static void
testDecodeElsewhere(void)
{
	struct bulk_probe_decode d;
	uint8_t frag[2 * LINE];
	uint32_t means;

	means = BLOCK_PA + 3;
	makeFrag(frag, 3, 61, BLOCK_PA + 2 * PAGE_SIZE + 3, 0);
	decode(frag, 3, 61, means, &d);
	check("decode: another page of the block", d.found &&
	    d.read == BLOCK_PA + 2 * PAGE_SIZE + 3 && d.agree == d.words);
	makeFrag(frag, 63, 61, BLOCK_PA + 2 * PAGE_SIZE + 0x200, 0);
	decode(frag, 63, 61, BLOCK_PA + 63, &d);
	check("decode: another offset, other alignment", d.found &&
	    d.read == BLOCK_PA + 2 * PAGE_SIZE + 0x200 &&
	    d.agree == d.words && d.same < d.known);
	makeFrag(frag, 0, 61, BLOCK_PA + 1, 0);
	decode(frag, 0, 61, BLOCK_PA, &d);
	check("decode: one byte past the entry", d.found &&
	    d.read == BLOCK_PA + 1);
}

/* Echoes that hold no address of the fill. */
static void
testDecodeNone(void)
{
	struct bulk_probe_decode d;
	uint8_t frag[2 * LINE];
	unsigned int i;

	makeFrag(frag, 0, 61, 0, 0);
	decode(frag, 0, 61, BLOCK_PA, &d);
	check("decode: zeros give no address", !d.found && d.words == 15 &&
	    d.agree == 1 && d.first == 0 && d.known == 61);
	makeFrag(frag, 3, 61, 0, 0);
	for (i = 0; i < 61; i++)
		frag[i] = (uint8_t)(0xdeadbeefu >> (8 * ((i + 3) & 3)));
	decode(frag, 3, 61, BLOCK_PA + 3, &d);
	check("decode: a 0xdeadbeef fill gives no address", !d.found &&
	    d.first == 0xdeadbeefu);
	makeFrag(frag, 3, 1, BLOCK_PA + 3, 0);
	decode(frag, 3, 1, BLOCK_PA + 3, &d);
	check("decode: 1 byte has no word but is compared", !d.found &&
	    d.words == 0 && d.known == 1 && d.same == 1);
}

/* One word alone, and one bad word among many. */
static void
testDecodeEdges(void)
{
	struct bulk_probe_decode d;
	uint8_t frag[2 * LINE];

	makeFrag(frag, 0, 4, BLOCK_PA + 8, 0);
	decode(frag, 0, 4, BLOCK_PA + 8, &d);
	check("decode: the only word is taken", d.found && d.words == 1 &&
	    d.agree == 1 && d.read == BLOCK_PA + 8);
	makeFrag(frag, 3, 61, BLOCK_PA + 3, 0);
	frag[10] ^= 0xff;
	decode(frag, 3, 61, BLOCK_PA + 3, &d);
	check("decode: one bad word is outvoted", d.found &&
	    d.read == BLOCK_PA + 3 && d.agree + 1 == d.words &&
	    d.same + 1 == d.known);
	makeFrag(frag, 3, 128, BLOCK_PA + 3, 0);
	decode(frag, 3, 128, BLOCK_PA + 3, &d);
	check("decode: 128 bytes, the full line between is not known",
	    d.found && d.read == BLOCK_PA + 3 && d.known == 64 &&
	    d.same == 64 && d.agree == d.words && d.words == 15);
}

#include "bulk-probe-test-scan.c"

int
main(void)
{
	testSplit();
	testFill();
	testEntries();
	testEntriesForm1();
	testDecodeRight();
	testDecodeElsewhere();
	testDecodeNone();
	testDecodeEdges();
	testNeedle();
	testMatch();
	printf("%u of %u passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
