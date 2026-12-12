/*
 * Host test of driver/bcm2835_i2s/bcm2835_i2s_calc.c, the kernel-independent
 * part of bcm2835_i2s: clock divider, clock manager words and the PCM
 * MODE/TXC/RXC values.  Expected values are worked out by hand from the
 * field tables of BCM2835 ARM Peripherals chapters 6.3 and 8.8.  Prints
 * PASS/FAIL per check and "N of M passed"; exits non-zero if one failed.
 */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>

#include "bcm2835_i2s_calc.h"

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
testDivider(void)
{
	struct i2s_clkdiv d;
	int err;

	err = i2s_clk_divider(500000000, 48000 * 64, 1, 1024, &d);
	check("PLLD 500 MHz to 3.072 MHz, MASH 1: DIVI 162 DIVF 779",
	    err == 0 && d.divi == 162 && d.divf == 779 && d.mash == 1);
	check("its average rate is 3071994 Hz",
	    i2s_clk_rate(500000000, &d, 1024) == 3071994);
	check("its DIV word is 0x5a0a230b", i2s_cm_div(&d) == 0x5a0a230b);

	err = i2s_clk_divider(19200000, 48000 * 64, 0, 1024, &d);
	check("oscillator 19.2 MHz, MASH 0: nearest integer 6, DIVF 0",
	    err == 0 && d.divi == 6 && d.divf == 0);
	check("its rate is 3.2 MHz", i2s_clk_rate(19200000, &d, 1024) ==
	    3200000);

	err = i2s_clk_divider(19200000, 44100 * 64, 1, 4096, &d);
	check("scale 4096: DIVF counts quarters of the 1024 steps",
	    err == 0 && d.divi == 6 && d.divf == 3288);

	check("MASH 4 is refused",
	    i2s_clk_divider(500000000, 3072000, 4, 1024, &d) == EINVAL);
	check("source 0 is refused",
	    i2s_clk_divider(0, 3072000, 1, 1024, &d) == EINVAL);
	check("target 0 is refused",
	    i2s_clk_divider(500000000, 0, 1, 1024, &d) == EINVAL);
	check("scale 0 is refused",
	    i2s_clk_divider(500000000, 3072000, 1, 0, &d) == EINVAL);
	check("scale above 4096 is refused",
	    i2s_clk_divider(500000000, 3072000, 1, 4097, &d) == EINVAL);
	check("divisor below the MASH 1 minimum of 2",
	    i2s_clk_divider(500000000, 400000000, 1, 1024, &d) == ERANGE);
	check("divisor above 4095",
	    i2s_clk_divider(500000000, 100, 1, 1024, &d) == ERANGE);
	check("MASH 3 peak above 25 MHz (500 / (10 - 3))",
	    i2s_clk_divider(500000000, 50000000, 3, 1024, &d) == ERANGE);
	check("MASH 2 at 5 MHz is in range",
	    i2s_clk_divider(500000000, 5000000, 2, 1024, &d) == 0 &&
	    d.divi == 100 && d.divf == 0);

	d.divi = 0;
	d.divf = 0;
	check("rate of an empty divider is 0", i2s_clk_rate(19200000, &d,
	    1024) == 0);
}

static void
testClockWords(void)
{
	check("CTL PLLD, MASH 1, enabled = 0x5a000216",
	    i2s_cm_ctl(CM_SRC_PLLD, 1, 1) == 0x5a000216);
	check("CTL oscillator, MASH 0, off = 0x5a000001",
	    i2s_cm_ctl(CM_SRC_OSC, 0, 0) == 0x5a000001);
	check("channel field width 32 at 0: WEX 1, WID 8",
	    i2s_chan_field(0, 32) == 0xc008);
	check("channel field width 8 at 1023", i2s_chan_field(1023, 8) ==
	    0x7ff0);
}

static void
checkFrame(const char *what, int format, int inv, int slave, uint32_t slot,
    uint32_t bits, uint32_t mode, uint32_t txc)
{
	struct i2s_link l;
	struct i2s_frame f;
	int err;

	l.format = format;
	l.bclk_inv = inv & 1;
	l.frame_inv = (inv >> 1) & 1;
	l.bclk_slave = slave;
	l.frame_slave = slave;
	l.slot_bits = slot;
	l.sample_bits = bits;
	err = i2s_frame_regs(&l, &f);
	check(what, err == 0 && f.mode == mode && f.txc == txc &&
	    f.rxc == txc);
}

static void
checkBad(const char *what, int format, uint32_t slot, uint32_t bits)
{
	struct i2s_link l = { 0 };
	struct i2s_frame f;

	l.format = format;
	l.slot_bits = slot;
	l.sample_bits = bits;
	check(what, i2s_frame_regs(&l, &f) == EINVAL);
}

static void
testFrames(void)
{
	checkFrame("I2S 2x32 clocks, 16 bits, master", I2S_FMT_I2S, 0, 0, 32,
	    16, 0x0350fc20, 0x40184218);
	checkFrame("I2S 2x32 clocks, 32 bits: not packed, WEX set",
	    I2S_FMT_I2S, 0, 0, 32, 32, 0x0050fc20, 0xc018c218);
	checkFrame("I2S inverted clock and frame, slave", I2S_FMT_I2S, 3, 1,
	    32, 16, 0x03a0fc20, 0x40184218);
	checkFrame("left justified 2x32, 16 bits", I2S_FMT_LJ, 0, 0, 32, 16,
	    0x0340fc20, 0x40084208);
	checkFrame("right justified 2x32, 24 bits", I2S_FMT_RJ, 0, 0, 32, 24,
	    0x0040fc20, 0xc080c280);
	checkFrame("DSP A 2x16, 16 bits", I2S_FMT_DSPA, 0, 0, 16, 16,
	    0x03407c01, 0x40184118);
	checkFrame("DSP B 2x16, 16 bits", I2S_FMT_DSPB, 0, 0, 16, 16,
	    0x03407c01, 0x40084108);

	checkBad("7 bits are refused", I2S_FMT_I2S, 32, 7);
	checkBad("33 bits are refused", I2S_FMT_I2S, 64, 33);
	checkBad("slot narrower than the sample", I2S_FMT_I2S, 16, 24);
	checkBad("slot of 513 clocks (frame above 1024)", I2S_FMT_I2S, 513, 16);
	checkBad("unknown format 5", 5, 32, 16);
}

int
main(void)
{
	testDivider();
	testClockWords();
	testFrames();
	printf("%u of %u passed\n", passed, total);
	return (passed == total ? 0 : 1);
}
