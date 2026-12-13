/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * bcm2835_i2s: the PCM clock manager entry (through bcm_cm.c) and the
 * PCM block registers.  Sequences follow BCM2835 ARM Peripherals 8.4
 * (configure with TXON/RXON off, clear the FIFOs, wait two PCM clocks with
 * the SYNC bit).
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>

#include <dev/ofw/openfirm.h>

#include "bcm_dmaring.h"
#include "bcm2835_i2s_calc.h"
#include "bcm2835_i2s_var.h"

/* Clear ENAB (source and MASH kept) and wait until the generator idles. */
void
i2s_clock_stop(struct bcm2835_i2s_softc *sc, uint32_t off)
{

	if (bcm_cm_stop(&sc->cm, off) != 0)
		device_printf(sc->dev, "clock 0x%x still busy\n", off);
}

/* Stop, set divider and source, then enable and wait for BUSY. */
int
i2s_clock_start(struct bcm2835_i2s_softc *sc, uint32_t off,
    const struct i2s_clkdiv *d, uint32_t src)
{

	return (bcm_cm_set(&sc->cm, off, i2s_cm_ctl(src, d->mash, 1),
	    i2s_cm_div(d)));
}

/* Rate of the clock manager source in use: PLLD or the oscillator. */
uint64_t
i2s_source_hz(const struct bcm2835_i2s_softc *sc)
{

	return (sc->cm_src == CM_SRC_PLLD ? sc->cm.plld_hz : sc->cm.osc_hz);
}

/*
 * Divider for a frame rate: two slots of I2S_SLOT_BITS clocks.  ENXIO when
 * cm_offset does not name a CTL/DIV pair inside the window.
 */
int
i2s_clock_for_rate(struct bcm2835_i2s_softc *sc, uint32_t rate,
    struct i2s_clkdiv *d)
{

	if (sc->cm_offset == 0 || !bcm_cm_has(&sc->cm, sc->cm_offset))
		return (ENXIO);
	return (i2s_clk_divider(i2s_source_hz(sc), (uint64_t)rate * 2 * I2S_SLOT_BITS,
	    sc->cm_mash, sc->cm_frac, d));
}

/*
 * Toggle SYNC and wait for the block to echo it, which takes two PCM
 * clocks: 0 when it did within usec, ETIMEDOUT when the PCM clock does not
 * run.
 */
int
i2s_sync_wait(struct bcm2835_i2s_softc *sc, int usec)
{
	uint32_t cs, want;
	int i;

	cs = I2S_READ(sc, I2S_CS) & ~(I2S_CS_TXERR | I2S_CS_RXERR);
	want = (cs & I2S_CS_SYNC) ^ I2S_CS_SYNC;
	I2S_WRITE(sc, I2S_CS, cs ^ I2S_CS_SYNC);
	for (i = 0; i <= usec; i++) {
		if ((I2S_READ(sc, I2S_CS) & I2S_CS_SYNC) == want)
			return (0);
		DELAY(1);
	}
	return (ETIMEDOUT);
}

/*
 * Enable the block with transmit and receive off and program the frame
 * of sc->link.  Interrupts stay off: the device tree gives the node none.
 */
int
i2s_pcm_setup(struct bcm2835_i2s_softc *sc)
{
	struct i2s_frame f;
	int error;

	error = i2s_frame_regs(&sc->link, &f);
	if (error != 0)
		return (error);
	I2S_WRITE(sc, I2S_CS, I2S_CS_EN | I2S_CS_STBY);
	I2S_WRITE(sc, I2S_MODE, f.mode);
	I2S_WRITE(sc, I2S_TXC, f.txc);
	I2S_WRITE(sc, I2S_RXC, f.rxc);
	I2S_WRITE(sc, I2S_DREQ, I2S_DREQ_VALUE(0x30, 0x20, 0x10, 0x30));
	I2S_WRITE(sc, I2S_INTEN, 0);
	I2S_WRITE(sc, I2S_INTSTC, 0xf);
	return (0);
}

/* Everything off; the block gates most of its logic with EN clear. */
void
i2s_pcm_off(struct bcm2835_i2s_softc *sc)
{

	I2S_WRITE(sc, I2S_CS, 0);
}
