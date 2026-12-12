/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * bcm2835_i2s: CPU side of audio_dai(4) and the playback DMA ring.
 *
 * The ring is I2S_NBLK blocks in one buffer below the DMA limit.  The
 * bcm_dma(4) API runs one control block per transfer, so the completion
 * callback of block n starts block n + 1 at once and then refills block n:
 * from the pcm buffer through audio_soc's interrupt handler, or not at all
 * for the self-test, whose ring keeps its fill word.  Between the end of a
 * block and the start of the next the PCM TX FIFO (DREQ level 0x30 words)
 * covers the callback latency; a miss shows as TXERR (tx_errors).
 * Capture is not in this version.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/lock.h>
#include <sys/mutex.h>
#include <sys/rman.h>

#include <machine/bus.h>

#include <dev/sound/pcm/sound.h>
#include <dev/sound/fdt/audio_dai.h>

#include <arm/broadcom/bcm2835/bcm2835_dma.h>

#include "audio_dai_if.h"
#include "bcm2835_i2s_calc.h"
#include "bcm2835_i2s_var.h"

CTASSERT(I2S_FMT_I2S == AUDIO_DAI_FORMAT_I2S);
CTASSERT(I2S_FMT_RJ == AUDIO_DAI_FORMAT_RJ);
CTASSERT(I2S_FMT_LJ == AUDIO_DAI_FORMAT_LJ);
CTASSERT(I2S_FMT_DSPA == AUDIO_DAI_FORMAT_DSPA);
CTASSERT(I2S_FMT_DSPB == AUDIO_DAI_FORMAT_DSPB);

#define	I2S_RATE_MIN		8000
#define	I2S_RATE_MAX		192000

static uint32_t i2s_fmts[] = {
	SND_FORMAT(AFMT_S16_LE, 2, 0),
	SND_FORMAT(AFMT_S32_LE, 2, 0),
	0
};
static struct pcmchan_caps i2s_caps = { I2S_RATE_MIN, I2S_RATE_MAX,
    i2s_fmts, 0 };

static void
i2s_dma_block(struct bcm2835_i2s_softc *sc, int blk)
{

	bcm_dma_start(sc->dma_ch, sc->dma_pa + blk * I2S_BLKSZ, sc->fifo_pa,
	    I2S_BLKSZ);
}

/* Clear a latched TXERR and count it. */
static void
i2s_count_txerr(struct bcm2835_i2s_softc *sc)
{
	uint32_t cs;

	cs = I2S_READ(sc, I2S_CS);
	if ((cs & I2S_CS_TXERR) == 0)
		return;
	sc->tx_errors++;
	I2S_WRITE(sc, I2S_CS, cs & ~I2S_CS_RXERR);
}

static void
i2s_dma_intr(int ch, void *arg)
{
	struct bcm2835_i2s_softc *sc;
	driver_intr_t *intr;

	sc = arg;
	I2S_LOCK(sc);
	if (!sc->running || ch != sc->dma_ch) {
		I2S_UNLOCK(sc);
		return;
	}
	sc->dma_fill = sc->dma_cur;
	sc->dma_cur = (sc->dma_cur + 1) % I2S_NBLK;
	i2s_dma_block(sc, sc->dma_cur);
	sc->blocks++;
	i2s_count_txerr(sc);
	intr = sc->intr;
	I2S_UNLOCK(sc);
	if (intr != NULL)
		intr(sc->intr_arg);
}

/*
 * Start playback (called locked): clock, frame, FIFO clear, DMA on block 0,
 * TXON once the DMA has filled the FIFO (TXD clear, at most 1 ms).  Every
 * word of the ring holds fill.
 */
int
i2s_play_start(struct bcm2835_i2s_softc *sc, uint32_t fill)
{
	struct i2s_clkdiv d;
	uint32_t *w;
	int ch, error, i;

	I2S_ASSERT_LOCKED(sc);
	if (sc->running)
		return (0);
	if (!sc->link.bclk_slave) {
		error = i2s_clock_for_rate(sc, sc->speed, &d);
		if (error == 0)
			error = i2s_clock_start(sc, sc->cm_offset, &d,
			    sc->cm_src);
		if (error != 0)
			return (error);
	}
	error = i2s_pcm_setup(sc);
	if (error == 0) {
		I2S_WRITE(sc, I2S_CS, I2S_READ(sc, I2S_CS) | I2S_CS_TXCLR);
		error = i2s_sync_wait(sc, 1000);
	}
	ch = BCM_DMA_CH_INVALID;
	if (error == 0) {
		ch = bcm_dma_allocate(BCM_DMA_CH_ANY);
		if (ch == BCM_DMA_CH_INVALID)
			error = EBUSY;
	}
	if (error != 0) {
		i2s_pcm_off(sc);
		if (!sc->link.bclk_slave)
			i2s_clock_stop(sc, sc->cm_offset);
		return (error);
	}
	w = (uint32_t *)sc->dma_buf;
	for (i = 0; i < I2S_NBLK * I2S_BLKSZ / 4; i++)
		w[i] = fill;
	bus_dmamap_sync(sc->dma_tag, sc->dma_map, BUS_DMASYNC_PREWRITE);
	bcm_dma_setup_src(ch, BCM_DMA_DREQ_NONE, BCM_DMA_INC_ADDR,
	    BCM_DMA_32BIT);
	bcm_dma_setup_dst(ch, I2S_DREQ_TX, BCM_DMA_SAME_ADDR, BCM_DMA_32BIT);
	bcm_dma_setup_intr(ch, i2s_dma_intr, sc);
	sc->dma_ch = ch;
	sc->dma_cur = 0;
	sc->play_ptr = 0;
	sc->running = 1;
	I2S_WRITE(sc, I2S_CS, I2S_READ(sc, I2S_CS) | I2S_CS_DMAEN);
	i2s_dma_block(sc, 0);
	for (i = 0; i < 1000 && (I2S_READ(sc, I2S_CS) & I2S_CS_TXD); i++)
		DELAY(1);
	I2S_WRITE(sc, I2S_CS, I2S_READ(sc, I2S_CS) | I2S_CS_TXON);
	return (0);
}

/* Stop playback (called locked); the DMA channel is reset and freed. */
void
i2s_play_stop(struct bcm2835_i2s_softc *sc)
{

	I2S_ASSERT_LOCKED(sc);
	if (!sc->running)
		return;
	sc->running = 0;
	I2S_WRITE(sc, I2S_CS, I2S_READ(sc, I2S_CS) & ~I2S_CS_TXON);
	i2s_count_txerr(sc);
	bcm_dma_free(sc->dma_ch);
	sc->dma_ch = BCM_DMA_CH_INVALID;
	i2s_pcm_off(sc);
	if (!sc->link.bclk_slave)
		i2s_clock_stop(sc, sc->cm_offset);
	sc->play_ptr = 0;
}

static int
bcm2835_i2s_dai_init(device_t dev, uint32_t format)
{
	struct bcm2835_i2s_softc *sc;
	struct i2s_link l;
	struct i2s_frame f;
	int clk, pol;

	sc = device_get_softc(dev);
	pol = AUDIO_DAI_FORMAT_POLARITY(format);
	clk = AUDIO_DAI_FORMAT_CLOCK(format);
	l = sc->link;
	l.format = AUDIO_DAI_FORMAT_FORMAT(format);
	l.bclk_inv = AUDIO_DAI_POLARITY_INVERTED_BCLK(pol) != 0;
	l.frame_inv = AUDIO_DAI_POLARITY_INVERTED_FRAME(pol) != 0;
	/* The CPU side is master of what the format calls CBM / CFM. */
	l.bclk_slave = clk == AUDIO_DAI_CLOCK_CBS_CFM ||
	    clk == AUDIO_DAI_CLOCK_CBS_CFS;
	l.frame_slave = clk == AUDIO_DAI_CLOCK_CBM_CFS ||
	    clk == AUDIO_DAI_CLOCK_CBS_CFS;
	if (i2s_frame_regs(&l, &f) != 0)
		return (EINVAL);
	I2S_LOCK(sc);
	sc->link = l;
	I2S_UNLOCK(sc);
	return (0);
}

static int
bcm2835_i2s_dai_setup_intr(device_t dev, driver_intr_t intr, void *arg)
{
	struct bcm2835_i2s_softc *sc;

	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	sc->intr = intr;
	sc->intr_arg = arg;
	I2S_UNLOCK(sc);
	return (0);
}

/* No MCLK pin: the rate of mclk-fs is not used. */
static int
bcm2835_i2s_dai_set_sysclk(device_t dev, uint32_t rate, int dai_dir)
{

	return (0);
}

static int
bcm2835_i2s_dai_trigger(device_t dev, int go, int pcm_dir)
{
	struct bcm2835_i2s_softc *sc;
	int error;

	if (pcm_dir != PCMDIR_PLAY)
		return (EINVAL);
	sc = device_get_softc(dev);
	error = 0;
	I2S_LOCK(sc);
	switch (go) {
	case PCMTRIG_START:
		error = i2s_play_start(sc, 0);
		break;
	case PCMTRIG_STOP:
	case PCMTRIG_ABORT:
		i2s_play_stop(sc);
		break;
	}
	I2S_UNLOCK(sc);
	return (error);
}

static struct pcmchan_caps *
bcm2835_i2s_dai_get_caps(device_t dev)
{

	return (&i2s_caps);
}

static uint32_t
bcm2835_i2s_dai_get_ptr(device_t dev, int pcm_dir)
{
	struct bcm2835_i2s_softc *sc;
	uint32_t ptr;

	if (pcm_dir != PCMDIR_PLAY)
		return (0);
	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	ptr = sc->play_ptr;
	I2S_UNLOCK(sc);
	return (ptr);
}

static uint32_t
bcm2835_i2s_dai_set_chanformat(device_t dev, uint32_t format)
{
	struct bcm2835_i2s_softc *sc;
	uint32_t bits;

	if (AFMT_CHANNEL(format) != 2)
		return (EINVAL);
	switch (AFMT_ENCODING(format)) {
	case AFMT_S16_LE:
		bits = 16;
		break;
	case AFMT_S32_LE:
		bits = 32;
		break;
	default:
		return (EINVAL);
	}
	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	sc->link.sample_bits = bits;
	I2S_UNLOCK(sc);
	return (0);
}

static uint32_t
bcm2835_i2s_dai_set_chanspeed(device_t dev, uint32_t speed)
{
	struct bcm2835_i2s_softc *sc;

	speed = MAX(I2S_RATE_MIN, MIN(speed, I2S_RATE_MAX));
	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	sc->speed = speed;
	I2S_UNLOCK(sc);
	return (speed);
}

/*
 * Refill the block the DMA has just played from the pcm buffer; what the
 * buffer lacks is silence and counts as an underrun.
 */
static int
bcm2835_i2s_dai_intr(device_t dev, struct snd_dbuf *play_buf,
    struct snd_dbuf *rec_buf)
{
	struct bcm2835_i2s_softc *sc;
	uint8_t *dst;
	uint32_t first, n, ptr, size;

	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	if (!sc->running || play_buf == NULL) {
		I2S_UNLOCK(sc);
		return (0);
	}
	dst = sc->dma_buf + sc->dma_fill * I2S_BLKSZ;
	size = play_buf->bufsize;
	n = MIN(sndbuf_getready(play_buf), I2S_BLKSZ) & ~7u;
	ptr = sndbuf_getreadyptr(play_buf);
	first = MIN(n, size - ptr);
	memcpy(dst, play_buf->buf + ptr, first);
	memcpy(dst + first, play_buf->buf, n - first);
	if (n < I2S_BLKSZ) {
		memset(dst + n, 0, I2S_BLKSZ - n);
		sc->underruns++;
	}
	bus_dmamap_sync(sc->dma_tag, sc->dma_map, BUS_DMASYNC_PREWRITE);
	sc->play_ptr = (sc->play_ptr + n) % size;
	I2S_UNLOCK(sc);
	return (AUDIO_DAI_PLAY_INTR);
}

static device_method_t bcm2835_i2s_dai_methods[] = {
	DEVMETHOD(audio_dai_init,		bcm2835_i2s_dai_init),
	DEVMETHOD(audio_dai_setup_intr,		bcm2835_i2s_dai_setup_intr),
	DEVMETHOD(audio_dai_set_sysclk,		bcm2835_i2s_dai_set_sysclk),
	DEVMETHOD(audio_dai_trigger,		bcm2835_i2s_dai_trigger),
	DEVMETHOD(audio_dai_get_caps,		bcm2835_i2s_dai_get_caps),
	DEVMETHOD(audio_dai_get_ptr,		bcm2835_i2s_dai_get_ptr),
	DEVMETHOD(audio_dai_set_chanformat,	bcm2835_i2s_dai_set_chanformat),
	DEVMETHOD(audio_dai_set_chanspeed,	bcm2835_i2s_dai_set_chanspeed),
	DEVMETHOD(audio_dai_intr,		bcm2835_i2s_dai_intr),
	DEVMETHOD_END
};

/* Merged into the driver's method table by bcm2835_i2s.c. */
DEFINE_CLASS_0(bcm2835_i2s_dai, bcm2835_i2s_dai_class,
    bcm2835_i2s_dai_methods, 0);
