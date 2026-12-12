/*
 * Host test of driver/common/bcm_dmaring.c.  Built and run by
 * tests/dmaring-test.sh.  Prints PASS/FAIL per check and "N of M passed";
 * exits non-zero if a check failed.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bcm_dmaring.h"

#define	CB_BUS		0xc0100000u
#define	DATA_BUS	0xc0100080u
#define	FIFO_BUS	0x7e20c018u	/* PWM FIF1 on the VideoCore bus */
#define	PERIOD_BYTES	4096u
#define	RING		4u

static unsigned int total, passed;

static void
check(const char *what, int ok)
{
	total++;
	if (ok)
		passed++;
	printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}

static void
testTi(void)
{
	check("ti of DREQ 5 (PWM) is WAIT_RESP, DEST_DREQ, SRC_INC, PERMAP 5",
	    dmaring_ti(5) == 0x00050148u);
	check("ti of DREQ 2 (PCM TX) has PERMAP 2",
	    dmaring_ti(2) == 0x00020148u);
}

static void
testChain(void)
{
	struct dmaring_cb cb[RING];
	unsigned int i;
	int ok;

	memset(cb, 0xee, sizeof(cb));
	dmaring_chain(cb, RING, CB_BUS, DATA_BUS, PERIOD_BYTES, FIFO_BUS, 5);
	ok = 1;
	for (i = 0; i < RING; i++) {
		ok &= cb[i].ti == dmaring_ti(5);
		ok &= cb[i].src == DATA_BUS + i * PERIOD_BYTES;
		ok &= cb[i].dst == FIFO_BUS;
		ok &= cb[i].len == PERIOD_BYTES;
		ok &= cb[i].stride == 0 && cb[i].pad[0] == 0 &&
		    cb[i].pad[1] == 0;
	}
	check("every block sends its period to the FIFO", ok);
	check("block 0 names block 1", cb[0].next == CB_BUS + 32);
	check("block 2 names block 3", cb[2].next == CB_BUS + 96);
	check("the last block names the first", cb[RING - 1].next == CB_BUS);
	check("a block is 32 bytes",
	    sizeof(struct dmaring_cb) == DMARING_CB_SIZE &&
	    DMARING_CB_SIZE == 32);
	dmaring_chain(cb, 2, CB_BUS, DATA_BUS, PERIOD_BYTES, FIFO_BUS, 2);
	check("a ring of 2 blocks names 1 then 0",
	    cb[0].next == CB_BUS + 32 && cb[1].next == CB_BUS &&
	    cb[1].ti == dmaring_ti(2));
}

static void
testIndex(void)
{
	check("index of the first block is 0",
	    dmaring_cb_index(CB_BUS, CB_BUS, RING) == 0);
	check("index of the last block is 3",
	    dmaring_cb_index(CB_BUS + 96, CB_BUS, RING) == 3);
	check("address below the ring is -1",
	    dmaring_cb_index(CB_BUS - 32, CB_BUS, RING) == -1);
	check("address past the ring is -1",
	    dmaring_cb_index(CB_BUS + 128, CB_BUS, RING) == -1);
	check("address inside a block is -1",
	    dmaring_cb_index(CB_BUS + 8, CB_BUS, RING) == -1);
	check("address 0 (channel idle) is -1",
	    dmaring_cb_index(0, CB_BUS, RING) == -1);
}

static void
testToFill(void)
{
	check("nothing to fill when play equals next_fill",
	    dmaring_to_fill(2, 2, RING) == 0);
	check("one period after the DMA moved on",
	    dmaring_to_fill(1, 0, RING) == 1);
	check("wraps around the ring", dmaring_to_fill(0, 3, RING) == 1);
	check("n - 1 when only the playing period was left",
	    dmaring_to_fill(1, 2, RING) == RING - 1);
}

int
main(void)
{
	testTi();
	testChain();
	testIndex();
	testToFill();
	printf("%u of %u passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
