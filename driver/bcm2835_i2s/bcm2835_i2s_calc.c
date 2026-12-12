/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Kernel-independent part of bcm2835_i2s: clock divider and frame/channel
 * register values.  Built into the module and, unchanged, into the host
 * test tests/i2s-calc-test.c.
 */

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/errno.h>
#else
#include <errno.h>
#include <stdint.h>
#endif

#include "bcm2835_i2s_calc.h"

/*
 * Lowest integer divisor per MASH stage and how far below DIVI the
 * divisor dips (Table 6-32): the output peaks at src / (DIVI - dip).
 */
static const uint32_t mash_min_divi[4] = { 1, 2, 3, 5 };
static const uint32_t mash_dip[4] = { 0, 0, 1, 3 };

/*
 * Divider for target_hz from src_hz.  frac_scale is the value of DIVF
 * that adds 1 to the divisor (1024 in Table 6-32; the field is 12 bits
 * wide, so the scale is a parameter until a board settles it).  MASH 0
 * rounds to the nearest integer divisor.  Returns 0, EINVAL for bad
 * arguments or ERANGE when the divisor or the peak output is out of range.
 */
int
i2s_clk_divider(uint64_t src_hz, uint64_t target_hz, uint32_t mash,
    uint32_t frac_scale, struct i2s_clkdiv *d)
{
	uint64_t scaled, divi;

	if (src_hz == 0 || target_hz == 0 || mash > 3 || frac_scale == 0 ||
	    frac_scale > CM_DIVF_MAX + 1)
		return (EINVAL);
	if (mash == 0)
		scaled = (src_hz + target_hz / 2) / target_hz * frac_scale;
	else
		scaled = (src_hz * frac_scale + target_hz / 2) / target_hz;
	divi = scaled / frac_scale;
	if (divi < mash_min_divi[mash] || divi > CM_DIVI_MAX)
		return (ERANGE);
	if (mash != 0 && src_hz / (divi - mash_dip[mash]) > CM_MASH_MAX_HZ)
		return (ERANGE);
	d->divi = (uint32_t)divi;
	d->divf = (uint32_t)(scaled % frac_scale);
	d->mash = mash;
	return (0);
}

/* Average output rate of a divider, rounded to the nearest hertz. */
uint64_t
i2s_clk_rate(uint64_t src_hz, const struct i2s_clkdiv *d, uint32_t frac_scale)
{
	uint64_t scaled;

	scaled = (uint64_t)d->divi * frac_scale + d->divf;
	if (scaled == 0)
		return (0);
	return ((src_hz * frac_scale + scaled / 2) / scaled);
}

/* CM_xxCTL word with the password. */
uint32_t
i2s_cm_ctl(uint32_t src, uint32_t mash, int enable)
{

	return (CM_PASSWD | CM_CTL_MASH(mash) | (enable ? CM_CTL_ENAB : 0) |
	    (src & CM_CTL_SRC_MASK));
}

/* CM_xxDIV word with the password. */
uint32_t
i2s_cm_div(const struct i2s_clkdiv *d)
{

	return (CM_PASSWD | ((d->divi & CM_DIVI_MAX) << 12) |
	    (d->divf & CM_DIVF_MAX));
}

/*
 * One channel of TXC_A/RXC_A in the low 16 bits (the CH2 layout; CH1 is
 * the same shifted by 16): WEX, EN, POS, WID with width = WEX * 16 +
 * WID + 8.
 */
uint32_t
i2s_chan_field(uint32_t pos, uint32_t width)
{
	uint32_t w;

	w = width - 8;
	return ((((w >> 4) & 1) << 15) | (1u << 14) | ((pos & 0x3ff) << 4) |
	    (w & 0xf));
}

/*
 * MODE_A, TXC_A and RXC_A for a two-channel link.  A frame is two slots.
 * The normal bit clock changes data on its falling edge and samples on its
 * rising edge, the reverse of the block's reset state, so it sets CLKI.
 * I2S: frame sync low for the first slot, data one clock late.  Left
 * justified: sync high for the first slot.  Right justified: data end at
 * the slot end.  DSP A/B: one-clock pulse, channels back to back, one
 * clock late (A) or at once (B).  16-bit samples use packed mode (one
 * FIFO word per frame, first channel in the low half).
 */
int
i2s_frame_regs(const struct i2s_link *l, struct i2s_frame *f)
{
	uint32_t slot, bits, fslen, fsi, pos1, pos2;

	slot = l->slot_bits;
	bits = l->sample_bits;
	if (bits < 8 || bits > 32 || slot < bits || slot > 512)
		return (EINVAL);
	switch (l->format) {
	case I2S_FMT_I2S:
		fslen = slot; fsi = 1; pos1 = 1; pos2 = slot + 1;
		break;
	case I2S_FMT_LJ:
		fslen = slot; fsi = 0; pos1 = 0; pos2 = slot;
		break;
	case I2S_FMT_RJ:
		fslen = slot; fsi = 0; pos1 = slot - bits; pos2 = 2 * slot - bits;
		break;
	case I2S_FMT_DSPA:
		fslen = 1; fsi = 0; pos1 = 1; pos2 = 1 + bits;
		break;
	case I2S_FMT_DSPB:
		fslen = 1; fsi = 0; pos1 = 0; pos2 = bits;
		break;
	default:
		return (EINVAL);
	}
	if (l->frame_inv)
		fsi ^= 1;
	f->mode = I2S_MODE_FSLEN(fslen) | I2S_MODE_FLEN(2 * slot - 1) |
	    (fsi ? I2S_MODE_FSI : 0) | (l->bclk_inv ? 0 : I2S_MODE_CLKI) |
	    (l->bclk_slave ? I2S_MODE_CLKM : 0) |
	    (l->frame_slave ? I2S_MODE_FSM : 0) |
	    (bits == 16 ? I2S_MODE_FTXP | I2S_MODE_FRXP : 0);
	f->txc = (i2s_chan_field(pos1, bits) << 16) | i2s_chan_field(pos2, bits);
	f->rxc = f->txc;
	return (0);
}
