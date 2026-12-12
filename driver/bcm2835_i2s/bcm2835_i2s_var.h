/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * bcm2835_i2s: shared state of the PCM/I2S driver.
 *
 *   bcm2835_i2s.c       newbus glue, resources, pins
 *   bcm2835_i2s_hw.c    clock manager entry and PCM block programming
 *   bcm2835_i2s_dai.c   audio_dai(4) CPU side and the DMA playback ring
 *   bcm2835_i2s_test.c  test-only sysctls (clock probe, self-test)
 *   bcm2835_i2s_calc.c  register values, host-tested
 */

#ifndef _BCM2835_I2S_VAR_H_
#define	_BCM2835_I2S_VAR_H_

#define	I2S_NBLK		2	/* DMA blocks in the ring */
#define	I2S_BLKSZ		4096	/* bytes per DMA block */
#define	I2S_SLOT_BITS		32	/* clocks per channel: 64 fs */
#define	I2S_DREQ_TX		2	/* DMA DREQ of PCM TX (4.2.1.3) */
#define	I2S_DREQ_RX		3	/* DMA DREQ of PCM RX */
#define	I2S_RESULT_LEN		256

/*
 * Measured on a Pi 3 B (BCM2837), docs/i2s.md: the clock manager entry
 * whose CTL makes the PCM block's SYNC bit echo, and the DIVF value that
 * adds 1 to the divisor (frame rates match 4096, not the datasheet's 1024).
 */
#define	I2S_CM_OFFSET		0x98
#define	I2S_CM_FRAC		4096

struct bcm2835_i2s_softc {
	device_t		dev;
	struct mtx		mtx;
	struct resource		*mem;
	vm_paddr_t		fifo_pa;	/* FIFO_A, ARM physical */

	/* Clock manager window (owned by bcm2835_clkman, mapped here). */
	vm_paddr_t		cm_pa;
	vm_size_t		cm_size;
	void			*cm_va;
	uint32_t		cm_offset;	/* CTL of the PCM entry */
	uint32_t		cm_src;		/* CM_SRC_* */
	uint64_t		osc_hz;		/* oscillator, from the DT */
	uint32_t		cm_mash;
	uint32_t		cm_frac;	/* DIVF scale */

	/* Link set by audio_dai init/format/speed. */
	struct i2s_link		link;
	uint32_t		speed;

	/* Playback DMA ring. */
	bus_dma_tag_t		dma_tag;
	bus_dmamap_t		dma_map;
	uint8_t			*dma_buf;
	bus_addr_t		dma_pa;
	int			dma_ch;
	int			dma_cur;	/* block the DMA plays */
	int			dma_fill;	/* block to refill */
	int			running;
	uint32_t		play_ptr;
	driver_intr_t		*intr;
	void			*intr_arg;

	/* Pins of pinctrl-0, set back to inputs at detach. */
	device_t		gpio_dev;
	uint32_t		*pins;
	int			npins;

	/* Counters and the last self-test line. */
	u_long			blocks;
	u_long			tx_errors;
	u_long			underruns;
	char			result[I2S_RESULT_LEN];
};

#define	I2S_LOCK(sc)		mtx_lock(&(sc)->mtx)
#define	I2S_UNLOCK(sc)		mtx_unlock(&(sc)->mtx)
#define	I2S_ASSERT_LOCKED(sc)	mtx_assert(&(sc)->mtx, MA_OWNED)
#define	I2S_READ(sc, r)		bus_read_4((sc)->mem, (r))
#define	I2S_WRITE(sc, r, v)	bus_write_4((sc)->mem, (r), (v))

/* bcm2835_i2s_hw.c */
uint32_t	i2s_cm_read(struct bcm2835_i2s_softc *sc, uint32_t off);
void		i2s_cm_write(struct bcm2835_i2s_softc *sc, uint32_t off,
		    uint32_t v);
int		i2s_clock_start(struct bcm2835_i2s_softc *sc, uint32_t off,
		    const struct i2s_clkdiv *d, uint32_t src);
void		i2s_clock_stop(struct bcm2835_i2s_softc *sc, uint32_t off);
int		i2s_clock_for_rate(struct bcm2835_i2s_softc *sc,
		    uint32_t rate, struct i2s_clkdiv *d);
int		i2s_sync_wait(struct bcm2835_i2s_softc *sc, int usec);
int		i2s_pcm_setup(struct bcm2835_i2s_softc *sc);
void		i2s_pcm_off(struct bcm2835_i2s_softc *sc);

/* bcm2835_i2s_dai.c */
int		i2s_play_start(struct bcm2835_i2s_softc *sc, uint32_t fill);
void		i2s_play_stop(struct bcm2835_i2s_softc *sc);

/* bcm2835_i2s_test.c */
void		i2s_test_sysctls(struct bcm2835_i2s_softc *sc);

#endif	/* _BCM2835_I2S_VAR_H_ */
