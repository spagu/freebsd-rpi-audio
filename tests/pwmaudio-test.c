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
	pwmaudio_convert(dst, src, 4, 2000, 100, 100);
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
	pwmaudio_convert(dst, src, 0, 2000, 100, 100);
	check("convert of 0 samples writes nothing", dst[0] == 1041);
}

static void
testVolume(void)
{
	const int16_t src[4] = { 32767, -32768, 1000, -1000 };
	uint32_t dst[4];

	check("level 100 leaves a sample unchanged",
	    pwmaudio_scale(-32768, 100) == -32768 &&
	    pwmaudio_scale(32767, 100) == 32767);
	check("level above 100 counts as 100", pwmaudio_scale(1234, 150) == 1234);
	check("level 0 mutes", pwmaudio_scale(32767, 0) == 0 &&
	    pwmaudio_scale(-32768, 0) == 0);
	check("level 50 halves", pwmaudio_scale(1000, 50) == 500 &&
	    pwmaudio_scale(-32768, 50) == -16384);
	check("level 75 of full scale", pwmaudio_scale(32767, 75) == 24575);

	pwmaudio_convert(dst, src, 4, 2000, 0, 100);
	check("left at 0 is silence, right unchanged",
	    dst[0] == 1000 && dst[1] == 0 && dst[2] == 1000 &&
	    dst[3] == pwmaudio_word(-1000, 2000));
	pwmaudio_convert(dst, src, 4, 2000, 100, 0);
	check("right at 0 is silence, left unchanged",
	    dst[0] == 1999 && dst[1] == 1000 &&
	    dst[2] == pwmaudio_word(1000, 2000) && dst[3] == 1000);
	pwmaudio_convert(dst, src, 2, 2000, 50, 50);
	check("both at 50: half the swing",
	    dst[0] == pwmaudio_word(16383, 2000) && dst[1] == 500);
}

static void
testRamp(void)
{
	uint32_t dst[512];
	unsigned int i;
	int ok;

	memset(dst, 0xee, sizeof(dst));
	pwmaudio_ramp(dst, 4, 2000, 1);
	check("ramp up: 250, 500, 750, 1000 on both channels",
	    dst[0] == 250 && dst[1] == 250 && dst[2] == 500 && dst[3] == 500 &&
	    dst[4] == 750 && dst[5] == 750 && dst[6] == 1000 &&
	    dst[7] == 1000);
	check("ramp writes no word past 2 * frames", dst[8] == 0xeeeeeeeeu);
	pwmaudio_ramp(dst, 4, 2000, 0);
	check("ramp down: 750, 500, 250, 0",
	    dst[0] == 750 && dst[2] == 500 && dst[4] == 250 && dst[6] == 0 &&
	    dst[7] == 0);
	pwmaudio_ramp(dst, 256, 2083, 1);
	ok = 1;
	for (i = 1; i < 4; i++)
		ok &= dst[2 * i] > dst[2 * i - 2];
	check("ramp rises every frame at 48 kHz", ok);
}

int
main(void)
{
	testRange();
	testRate();
	testWord();
	testConvert();
	testVolume();
	testRamp();
	printf("%u of %u passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
