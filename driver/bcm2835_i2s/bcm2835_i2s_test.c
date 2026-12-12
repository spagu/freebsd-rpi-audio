/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * bcm2835_i2s: test-only sysctls.  None of them is needed for playback.
 *
 *   cm_dump       clock manager CTL/DIV pairs 0x000-0x1f8 that are not 0
 *   clock_probe   write an offset: if that CTL is idle, run it from the
 *                 oscillator and see whether the PCM block's SYNC bit is
 *                 echoed (it is only when the PCM clock runs); the entry is
 *                 then stopped and its old CTL/DIV written back
 *   selftest      write 1: SYNC without and with the clock, FIFO depth,
 *                 TX and RX word rates by polling; 2: loop-back of a
 *                 pattern from DOUT to DIN (needs a jumper); 3: DMA ring
 *                 for at least 24 blocks
 *   result        the line of the last probe or self-test
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sbuf.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <machine/stdarg.h>

#include <machine/bus.h>

#include "bcm_dmaring.h"
#include "bcm2835_i2s_calc.h"
#include "bcm2835_i2s_var.h"

#define	CM_DUMP_END		0x200
#define	TEST_DEPTH_MAX		256

/* Loop-back pattern: word i carries i + 1 in its low half. */
#define	TEST_WORD(i)	((((i) + 1) & 0xffff) | \
			((((i) + 1) ^ 0xa5a5) & 0xffff) << 16)

static int
i2s_sysctl_cm_dump(SYSCTL_HANDLER_ARGS)
{
	struct bcm2835_i2s_softc *sc;
	struct sbuf sb;
	uint32_t ctl, div, off;
	int error;

	sc = arg1;
	sbuf_new_for_sysctl(&sb, NULL, 1024, req);
	for (off = 0; off < CM_DUMP_END; off += 8) {
		ctl = i2s_cm_read(sc, off);
		div = i2s_cm_read(sc, off + 4);
		if ((ctl | div) != 0)
			sbuf_printf(&sb, "\n0x%03x ctl %08x div %08x", off, ctl,
			    div);
	}
	error = sbuf_finish(&sb);
	sbuf_delete(&sb);
	return (error);
}

static void
i2s_result(struct bcm2835_i2s_softc *sc, const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(sc->result, sizeof(sc->result), fmt, ap);
	va_end(ap);
	device_printf(sc->dev, "%s\n", sc->result);
}

/* Master, I2S, 16-bit packed: one FIFO word per frame. */
static void
i2s_test_link(struct bcm2835_i2s_softc *sc)
{

	sc->link.format = I2S_FMT_I2S;
	sc->link.bclk_inv = sc->link.frame_inv = 0;
	sc->link.bclk_slave = sc->link.frame_slave = 0;
	sc->link.sample_bits = 16;
}

static void
i2s_cs_set(struct bcm2835_i2s_softc *sc, uint32_t set, uint32_t clear)
{

	I2S_WRITE(sc, I2S_CS, (I2S_READ(sc, I2S_CS) | set) & ~clear);
}

static int
i2s_clock_probe(struct bcm2835_i2s_softc *sc, uint32_t off)
{
	struct i2s_clkdiv d = { .divi = 8, .divf = 0, .mash = 0 };
	struct i2s_link saved;
	uint32_t ctl, div;
	int before, busy, after;

	ctl = i2s_cm_read(sc, off);
	div = i2s_cm_read(sc, off + 4);
	if ((ctl & (CM_CTL_ENAB | CM_CTL_BUSY)) != 0) {
		i2s_result(sc, "clock probe 0x%03x: ctl %08x div %08x in use, "
		    "not touched", off, ctl, div);
		return (0);
	}
	saved = sc->link;
	i2s_test_link(sc);
	i2s_pcm_setup(sc);
	before = i2s_sync_wait(sc, 1000) == 0;
	busy = i2s_clock_start(sc, off, &d, CM_SRC_OSC) == 0;
	after = i2s_sync_wait(sc, 1000) == 0;
	i2s_clock_stop(sc, off);
	i2s_cm_write(sc, off + 4, CM_PASSWD | (div & 0x00ffffff));
	i2s_cm_write(sc, off, CM_PASSWD | (ctl & 0x00ffffff));
	i2s_pcm_off(sc);
	sc->link = saved;
	i2s_result(sc, "clock probe 0x%03x: ctl %08x div %08x, busy %s, "
	    "sync before %s, sync after %s", off, ctl, div, busy ? "yes" : "no",
	    before ? "yes" : "no", after ? "yes" : "no");
	return (0);
}

static uint64_t
i2s_hz(uint64_t words, sbintime_t t)
{

	return (t > 0 ? words * SBT_1S / t : 0);
}

/* Polled: FIFO depth, TX drain rate, RX fill rate and zero words. */
static void
i2s_test_rates(struct bcm2835_i2s_softc *sc, int before, uint64_t want)
{
	sbintime_t t0, end, ttx, trx;
	uint32_t depth, got, nonzero, sent, words;
	int rxerr, txerr;

	words = sc->speed / 10;
	for (depth = 0; depth < TEST_DEPTH_MAX &&
	    (I2S_READ(sc, I2S_CS) & I2S_CS_TXD); depth++)
		I2S_WRITE(sc, I2S_FIFO, 0);
	t0 = sbinuptime();
	end = t0 + SBT_1S;
	i2s_cs_set(sc, I2S_CS_TXON, 0);
	for (sent = depth; sent < words && sbinuptime() < end;)
		if (I2S_READ(sc, I2S_CS) & I2S_CS_TXD) {
			I2S_WRITE(sc, I2S_FIFO, 0);
			sent++;
		}
	while (!(I2S_READ(sc, I2S_CS) & I2S_CS_TXE) && sbinuptime() < end)
		;
	ttx = sbinuptime() - t0;
	txerr = (I2S_READ(sc, I2S_CS) & I2S_CS_TXERR) != 0;
	i2s_cs_set(sc, I2S_CS_RXCLR, I2S_CS_TXON);
	i2s_sync_wait(sc, 1000);
	i2s_cs_set(sc, I2S_CS_RXON, 0);
	t0 = sbinuptime();
	end = t0 + SBT_1S;
	for (got = nonzero = 0; got < words && sbinuptime() < end;)
		if (I2S_READ(sc, I2S_CS) & I2S_CS_RXD) {
			nonzero += I2S_READ(sc, I2S_FIFO) != 0;
			got++;
		}
	trx = sbinuptime() - t0;
	rxerr = (I2S_READ(sc, I2S_CS) & I2S_CS_RXERR) != 0;
	i2s_result(sc, "selftest 1: sync before %s after yes, fifo %u words, "
	    "tx %u words %ju Hz, rx %u words %ju Hz (clock gives %ju Hz), "
	    "rx nonzero %u of %u, txerr %d rxerr %d", before ? "yes" : "no",
	    depth, sent, (uintmax_t)i2s_hz(sent, ttx), got,
	    (uintmax_t)i2s_hz(got, trx), (uintmax_t)want,
	    nonzero, got, txerr, rxerr);
}

/* Polled loop-back: what DIN receives against what DOUT sent. */
static void
i2s_test_loop(struct bcm2835_i2s_softc *sc)
{
	sbintime_t end;
	uint32_t got, match, sent, v, words;
	int64_t first;

	words = sc->speed / 10;
	for (sent = 0; sent < TEST_DEPTH_MAX &&
	    (I2S_READ(sc, I2S_CS) & I2S_CS_TXD); sent++)
		I2S_WRITE(sc, I2S_FIFO, TEST_WORD(sent));
	end = sbinuptime() + SBT_1S;
	i2s_cs_set(sc, I2S_CS_TXON | I2S_CS_RXON, 0);
	first = -1;
	got = match = 0;
	while (got < words && sbinuptime() < end) {
		if (sent < words + TEST_DEPTH_MAX &&
		    (I2S_READ(sc, I2S_CS) & I2S_CS_TXD)) {
			I2S_WRITE(sc, I2S_FIFO, TEST_WORD(sent));
			sent++;
		}
		if ((I2S_READ(sc, I2S_CS) & I2S_CS_RXD) == 0)
			continue;
		v = I2S_READ(sc, I2S_FIFO);
		if (first < 0 && v == 0)
			continue;
		if (first < 0)
			first = (int64_t)(v & 0xffff) - 1;
		match += v == TEST_WORD(first + got);
		got++;
	}
	i2s_result(sc, "selftest 2: loopback %u of %u words equal, first "
	    "pattern word %jd, txerr %d rxerr %d", match, got, (intmax_t)first,
	    (I2S_READ(sc, I2S_CS) & I2S_CS_TXERR) != 0,
	    (I2S_READ(sc, I2S_CS) & I2S_CS_RXERR) != 0);
}

/*
 * The DMA ring without audio_soc, for half a second or 24 blocks, whichever
 * is longer, so that one block is at most 4 % of the count.
 */
static int
i2s_test_dma(struct bcm2835_i2s_softc *sc, uint64_t want)
{
	sbintime_t t0, t;
	u_long b0, e0;
	char first[40];
	int ch, error, ticks;

	error = i2s_play_start(sc, TEST_WORD(0));
	if (error != 0)
		return (error);
	ch = sc->dma.ch;
	b0 = sc->blocks;
	e0 = sc->tx_errors;
	t0 = sbinuptime();
	ticks = MAX(hz / 2, (int)((uint64_t)24 * (I2S_BLKSZ / 4) * hz /
	    sc->speed));
	I2S_UNLOCK(sc);
	pause("i2sdma", ticks);
	I2S_LOCK(sc);
	t = sbinuptime() - t0;
	i2s_play_stop(sc);
	first[0] = '\0';
	if (sc->tx_err_block >= 0)
		snprintf(first, sizeof(first), " (first after block %ld)",
		    sc->tx_err_block);
	i2s_result(sc, "selftest 3: dma channel %d, %lu blocks in %ju ms, "
	    "%ju frames/s (clock gives %ju Hz), tx errors %lu%s", ch,
	    sc->blocks - b0, (uintmax_t)(t * 1000 / SBT_1S),
	    (uintmax_t)i2s_hz((uint64_t)(sc->blocks - b0) * I2S_BLKSZ / 4, t),
	    (uintmax_t)want, sc->tx_errors - e0, first);
	return (0);
}

static int
i2s_selftest(struct bcm2835_i2s_softc *sc, int mode)
{
	struct i2s_clkdiv d;
	struct i2s_link saved;
	uint64_t want;
	int before, error;

	error = i2s_clock_for_rate(sc, sc->speed, &d);
	if (error != 0)
		return (error);
	want = i2s_clk_rate(sc->cm_src == CM_SRC_OSC ? sc->osc_hz : 500000000,
	    &d, sc->cm_frac) / (2 * I2S_SLOT_BITS);
	saved = sc->link;
	i2s_test_link(sc);
	if (mode == 3) {
		error = i2s_test_dma(sc, want);
		sc->link = saved;
		return (error);
	}
	i2s_clock_stop(sc, sc->cm_offset);
	i2s_pcm_setup(sc);
	before = i2s_sync_wait(sc, 1000) == 0;
	error = i2s_clock_start(sc, sc->cm_offset, &d, sc->cm_src);
	if (error == 0) {
		i2s_cs_set(sc, I2S_CS_TXCLR | I2S_CS_RXCLR, 0);
		error = i2s_sync_wait(sc, 1000);
	}
	if (error == 0 && mode == 1)
		i2s_test_rates(sc, before, want);
	else if (error == 0)
		i2s_test_loop(sc);
	else
		i2s_result(sc, "selftest %d: PCM clock at 0x%03x does not run",
		    mode, sc->cm_offset);
	i2s_pcm_off(sc);
	i2s_clock_stop(sc, sc->cm_offset);
	sc->link = saved;
	return (0);
}

/* arg2: 0 clock_probe, 1 selftest. */
static int
i2s_sysctl_test(SYSCTL_HANDLER_ARGS)
{
	struct bcm2835_i2s_softc *sc;
	int error, val;

	sc = arg1;
	val = 0;
	error = sysctl_handle_int(oidp, &val, 0, req);
	if (error != 0 || req->newptr == NULL)
		return (error);
	I2S_LOCK(sc);
	if (sc->running || sc->intr != NULL)
		error = EBUSY;
	else if (arg2 == 0 && (val < 0 || val >= CM_DUMP_END || val % 8 != 0))
		error = EINVAL;
	else if (arg2 == 0)
		error = i2s_clock_probe(sc, val);
	else if (val < 1 || val > 3)
		error = EINVAL;
	else
		error = i2s_selftest(sc, val);
	I2S_UNLOCK(sc);
	return (error);
}

void
i2s_test_sysctls(struct bcm2835_i2s_softc *sc)
{
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid_list *tree;

	ctx = device_get_sysctl_ctx(sc->dev);
	tree = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_PROC(ctx, tree, OID_AUTO, "cm_dump",
	    CTLTYPE_STRING | CTLFLAG_RD | CTLFLAG_MPSAFE, sc, 0,
	    i2s_sysctl_cm_dump, "A", "clock manager pairs that are not 0");
	SYSCTL_ADD_PROC(ctx, tree, OID_AUTO, "clock_probe",
	    CTLTYPE_INT | CTLFLAG_WR | CTLFLAG_MPSAFE, sc, 0,
	    i2s_sysctl_test, "I", "test: run an idle clock entry, watch SYNC");
	SYSCTL_ADD_PROC(ctx, tree, OID_AUTO, "selftest",
	    CTLTYPE_INT | CTLFLAG_WR | CTLFLAG_MPSAFE, sc, 1,
	    i2s_sysctl_test, "I", "test: 1 clock and rates, 2 loop-back, 3 DMA");
	SYSCTL_ADD_U32(ctx, tree, OID_AUTO, "speed", CTLFLAG_RW, &sc->speed,
	    0, "frame rate of the next start");
	SYSCTL_ADD_STRING(ctx, tree, OID_AUTO, "result", CTLFLAG_RD,
	    sc->result, 0, "line of the last probe or self-test");
}
