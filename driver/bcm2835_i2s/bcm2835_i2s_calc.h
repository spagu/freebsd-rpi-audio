/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Register values of the BCM2835 PCM/I2S block and of its clock manager
 * entry, computed without the kernel so that tests/i2s-calc-test.sh can
 * build and run them on the host.  Field positions: BCM2835 ARM Peripherals,
 * chapter 8.8 (PCM) and chapter 6.3 (clock manager CTL/DIV layout).
 */

#ifndef _BCM2835_I2S_CALC_H_
#define	_BCM2835_I2S_CALC_H_

/* PCM registers, offsets from the block base (0x7e203000). */
#define	I2S_CS			0x00
#define	I2S_FIFO		0x04
#define	I2S_MODE		0x08
#define	I2S_RXC			0x0c
#define	I2S_TXC			0x10
#define	I2S_DREQ		0x14
#define	I2S_INTEN		0x18
#define	I2S_INTSTC		0x1c
#define	I2S_GRAY		0x20

/* CS_A */
#define	I2S_CS_EN		(1u << 0)
#define	I2S_CS_RXON		(1u << 1)
#define	I2S_CS_TXON		(1u << 2)
#define	I2S_CS_TXCLR		(1u << 3)
#define	I2S_CS_RXCLR		(1u << 4)
#define	I2S_CS_DMAEN		(1u << 9)
#define	I2S_CS_TXERR		(1u << 15)
#define	I2S_CS_RXERR		(1u << 16)
#define	I2S_CS_TXW		(1u << 17)
#define	I2S_CS_RXR		(1u << 18)
#define	I2S_CS_TXD		(1u << 19)
#define	I2S_CS_RXD		(1u << 20)
#define	I2S_CS_TXE		(1u << 21)
#define	I2S_CS_RXF		(1u << 22)
#define	I2S_CS_SYNC		(1u << 24)
#define	I2S_CS_STBY		(1u << 25)

/* MODE_A */
#define	I2S_MODE_FSLEN(n)	((uint32_t)(n) & 0x3ff)
#define	I2S_MODE_FLEN(n)	(((uint32_t)(n) & 0x3ff) << 10)
#define	I2S_MODE_FSI		(1u << 20)
#define	I2S_MODE_FSM		(1u << 21)
#define	I2S_MODE_CLKI		(1u << 22)
#define	I2S_MODE_CLKM		(1u << 23)
#define	I2S_MODE_FTXP		(1u << 24)
#define	I2S_MODE_FRXP		(1u << 25)
#define	I2S_MODE_CLK_DIS	(1u << 28)

/* DREQ_A: datasheet reset values (TX 0x30, RX 0x20, panic 0x10/0x30). */
#define	I2S_DREQ_VALUE(tx, rx, txp, rxp)				\
	((((uint32_t)(txp) & 0x7f) << 24) | (((uint32_t)(rxp) & 0x7f) << 16) | \
	(((uint32_t)(tx) & 0x7f) << 8) | ((uint32_t)(rx) & 0x7f))

/* Clock manager CTL/DIV (chapter 6.3, same layout for every entry). */
#define	CM_PASSWD		0x5a000000u
#define	CM_CTL_SRC_MASK		0xfu
#define	CM_CTL_ENAB		(1u << 4)
#define	CM_CTL_KILL		(1u << 5)
#define	CM_CTL_BUSY		(1u << 7)
#define	CM_CTL_MASH(n)		(((uint32_t)(n) & 3) << 9)
#define	CM_SRC_OSC		1
#define	CM_SRC_PLLD		6
#define	CM_DIVI_MAX		0xfff
#define	CM_DIVF_MAX		0xfff
#define	CM_MASH_MAX_HZ		25000000u

/* Formats; the values are those of AUDIO_DAI_FORMAT_* (audio_dai.h). */
#define	I2S_FMT_I2S		0
#define	I2S_FMT_RJ		1
#define	I2S_FMT_LJ		2
#define	I2S_FMT_DSPA		3
#define	I2S_FMT_DSPB		4

struct i2s_clkdiv {
	uint32_t	divi;
	uint32_t	divf;
	uint32_t	mash;
};

struct i2s_link {
	int		format;		/* I2S_FMT_* */
	int		bclk_inv;	/* inverted bit clock */
	int		frame_inv;	/* inverted frame sync */
	int		bclk_slave;	/* PCM_CLK is an input */
	int		frame_slave;	/* PCM_FS is an input */
	uint32_t	slot_bits;	/* clocks per channel slot */
	uint32_t	sample_bits;	/* data bits per channel */
};

struct i2s_frame {
	uint32_t	mode;
	uint32_t	txc;
	uint32_t	rxc;
};

int		i2s_clk_divider(uint64_t src_hz, uint64_t target_hz,
		    uint32_t mash, uint32_t frac_scale, struct i2s_clkdiv *d);
uint64_t	i2s_clk_rate(uint64_t src_hz, const struct i2s_clkdiv *d,
		    uint32_t frac_scale);
uint32_t	i2s_cm_ctl(uint32_t src, uint32_t mash, int enable);
uint32_t	i2s_cm_div(const struct i2s_clkdiv *d);
uint32_t	i2s_chan_field(uint32_t pos, uint32_t width);
int		i2s_frame_regs(const struct i2s_link *l, struct i2s_frame *f);

#endif	/* _BCM2835_I2S_CALC_H_ */
