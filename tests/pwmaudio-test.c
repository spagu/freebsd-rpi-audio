/*
 * Host test of driver/bcm2835_pwmaudio/pwmaudio_calc.c.  Built and run by
 * tests/pwmaudio-test.sh.  Prints PASS/FAIL per check and "N of M passed";
 * exits non-zero if a check failed.
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "pwmaudio_calc.h"

#define	CLOCK		100000000u	/* 500 MHz PLLD / 5, bcm2835_clkman */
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
testRange(void)
{
	check("range 48000 Hz is 2083", pwmaudio_range(CLOCK, 48000) == 2083);
	check("range 44100 Hz is 2268", pwmaudio_range(CLOCK, 44100) == 2268);
	check("range 8000 Hz is 12500", pwmaudio_range(CLOCK, 8000) == 12500);
	check("range of rate 0 is 0", pwmaudio_range(CLOCK, 0) == 0);
	check("range below the minimum is 0",
	    pwmaudio_range(CLOCK, CLOCK / (PWMAUDIO_RANGE_MIN - 1)) == 0);
	check("range at the minimum is kept",
	    pwmaudio_range(PWMAUDIO_RANGE_MIN * 1000u, 1000) ==
	    PWMAUDIO_RANGE_MIN);
	check("range of a 4 GHz-class clock does not overflow",
	    pwmaudio_range(0xffffffffu, 1) == 0xffffffffu);
}

static void
testRate(void)
{
	check("rate of range 2083 is 48008", pwmaudio_rate(CLOCK, 2083) == 48008);
	check("rate of range 2268 is 44092", pwmaudio_rate(CLOCK, 2268) == 44092);
	check("rate of range 0 is 0", pwmaudio_rate(CLOCK, 0) == 0);
	check("48000 Hz is met within 0.02%",
	    pwmaudio_rate(CLOCK, pwmaudio_range(CLOCK, 48000)) - 48000 < 10);
}

static void
testWord(void)
{
	check("word of -32768 is 0", pwmaudio_word(-32768, 2083) == 0);
	check("word of 0 is range / 2", pwmaudio_word(0, 2083) == 1041);
	check("word of 32767 is range - 1", pwmaudio_word(32767, 2083) == 2082);
	check("word of 0 with even range is half",
	    pwmaudio_word(0, 2000) == 1000);
	check("word grows with the sample",
	    pwmaudio_word(-1, 2083) <= pwmaudio_word(0, 2083) &&
	    pwmaudio_word(0, 2083) < pwmaudio_word(100, 2083));
	check("word of a large range does not overflow",
	    pwmaudio_word(32767, 0xffffffffu) == 0xfffeffffu);
}

static void
testConvert(void)
{
	const int16_t src[4] = { -32768, 0, 32767, 16384 };
	uint32_t dst[5];
	unsigned int i;
	int ok;

	memset(dst, 0xee, sizeof(dst));
	pwmaudio_convert(dst, src, 4, 2000);
	check("convert maps every sample",
	    dst[0] == 0 && dst[1] == 1000 && dst[2] == 1999 && dst[3] == 1500);
	check("convert writes no word past n", dst[4] == 0xeeeeeeeeu);

	memset(dst, 0xee, sizeof(dst));
	pwmaudio_silence(dst, 4, 2083);
	ok = 1;
	for (i = 0; i < 4; i++)
		ok &= dst[i] == 1041;
	check("silence is the word of sample 0", ok);
	check("silence writes no word past n", dst[4] == 0xeeeeeeeeu);
	pwmaudio_convert(dst, src, 0, 2000);
	check("convert of 0 samples writes nothing", dst[0] == 1041);
}

static void
testChain(void)
{
	struct pwmaudio_cb cb[RING];
	unsigned int i;
	int ok;

	check("ti is WAIT_RESP, DEST_DREQ, SRC_INC, PERMAP 5",
	    pwmaudio_ti() == 0x00050148u);
	memset(cb, 0xee, sizeof(cb));
	pwmaudio_chain(cb, RING, CB_BUS, DATA_BUS, PERIOD_BYTES, FIFO_BUS);
	ok = 1;
	for (i = 0; i < RING; i++) {
		ok &= cb[i].ti == pwmaudio_ti();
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
	check("a block is 32 bytes", sizeof(struct pwmaudio_cb) == 32);
}

static void
testIndex(void)
{
	check("index of the first block is 0",
	    pwmaudio_cb_index(CB_BUS, CB_BUS, RING) == 0);
	check("index of the last block is 3",
	    pwmaudio_cb_index(CB_BUS + 96, CB_BUS, RING) == 3);
	check("address below the ring is -1",
	    pwmaudio_cb_index(CB_BUS - 32, CB_BUS, RING) == -1);
	check("address past the ring is -1",
	    pwmaudio_cb_index(CB_BUS + 128, CB_BUS, RING) == -1);
	check("address inside a block is -1",
	    pwmaudio_cb_index(CB_BUS + 8, CB_BUS, RING) == -1);
	check("address 0 (channel idle) is -1",
	    pwmaudio_cb_index(0, CB_BUS, RING) == -1);
}

static void
testToFill(void)
{
	check("nothing to fill when play equals next_fill",
	    pwmaudio_to_fill(2, 2, RING) == 0);
	check("one period after the DMA moved on",
	    pwmaudio_to_fill(1, 0, RING) == 1);
	check("wraps around the ring", pwmaudio_to_fill(0, 3, RING) == 1);
	check("n - 1 when only the playing period was left",
	    pwmaudio_to_fill(1, 2, RING) == RING - 1);
}

int
main(void)
{
	testRange();
	testRate();
	testWord();
	testConvert();
	testChain();
	testIndex();
	testToFill();
	printf("%u of %u passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
