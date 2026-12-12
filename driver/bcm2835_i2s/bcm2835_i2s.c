/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * bcm2835_i2s: driver for the PCM/I2S block of the BCM2835 family
 * (compatible "brcm,bcm2835-i2s"), the CPU side of a simple-audio-card
 * link for audio_soc(4).  Newbus glue: resources, the clock manager
 * window, pins and the DMA ring.  Register work is in bcm2835_i2s_hw.c,
 * audio_dai(4) and DMA in bcm2835_i2s_dai.c, test sysctls in
 * bcm2835_i2s_test.c.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>
#include <sys/callout.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <sys/module.h>
#include <sys/mutex.h>
#include <sys/rman.h>
#include <sys/sysctl.h>
#include <sys/gpio.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <machine/bus.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>
#include <dev/ofw/ofw_subr.h>
#include <dev/fdt/fdt_pinctrl.h>

#include <dev/sound/pcm/sound.h>

#include <arm/broadcom/bcm2835/bcm2835_dma.h>
#include <arm/broadcom/bcm2835/bcm2835_vcbus.h>

#include "gpio_if.h"
#include "bcm_dmaring.h"
#include "bcm2835_i2s_calc.h"
#include "bcm2835_i2s_var.h"

/*
 * Test only: attach to a node whose status is "disabled", as the stock
 * device tree has it, so that the self-test runs without config.txt.
 */
static int i2s_attach_disabled;
TUNABLE_INT("hw.bcm2835_i2s.attach_disabled", &i2s_attach_disabled);

DECLARE_CLASS(bcm2835_i2s_dai_class);

static int
bcm2835_i2s_probe(device_t dev)
{

	if (!ofw_bus_is_compatible(dev, "brcm,bcm2835-i2s"))
		return (ENXIO);
	if (!ofw_bus_status_okay(dev) && !i2s_attach_disabled)
		return (ENXIO);
	device_set_desc(dev, "BCM2835 PCM/I2S");
	return (BUS_PROBE_DEFAULT);
}

/*
 * The clock manager window: the first `clocks' entry of our node names the
 * cprman node; its first `clocks' entry is the oscillator.  bcm2835_clkman
 * owns the window's resource, so it is mapped here without one.
 */
static int
i2s_map_cm(struct bcm2835_i2s_softc *sc)
{
	phandle_t cm, osc;
	pcell_t xref, hz;
	bus_addr_t pa;
	bus_size_t size;

	if (OF_getencprop(ofw_bus_get_node(sc->dev), "clocks", &xref,
	    sizeof(xref)) <= 0)
		return (ENXIO);
	cm = OF_node_from_xref(xref);
	if (ofw_reg_to_paddr(cm, 0, &pa, &size, NULL) != 0)
		return (ENXIO);
	if (OF_getencprop(cm, "clocks", &xref, sizeof(xref)) > 0) {
		osc = OF_node_from_xref(xref);
		if (OF_getencprop(osc, "clock-frequency", &hz,
		    sizeof(hz)) > 0)
			sc->osc_hz = hz;
	}
	sc->cm_pa = pa;
	sc->cm_size = size;
	sc->cm_va = pmap_mapdev(pa, size);
	return (0);
}

/* Remember the pins of pinctrl-0 and their controller, then set them. */
static void
i2s_pins(struct bcm2835_i2s_softc *sc)
{
	phandle_t cfg;
	pcell_t xref;

	if (OF_getencprop(ofw_bus_get_node(sc->dev), "pinctrl-0", &xref,
	    sizeof(xref)) <= 0)
		return;
	cfg = OF_node_from_xref(xref);
	sc->gpio_dev = OF_device_from_xref(OF_xref_from_node(OF_parent(cfg)));
	sc->npins = OF_getencprop_alloc_multi(cfg, "brcm,pins",
	    sizeof(*sc->pins), (void **)&sc->pins);
	if (fdt_pinctrl_configure_by_name(sc->dev, "default") != 0)
		device_printf(sc->dev, "pins not configured\n");
}

static void
i2s_pins_release(struct bcm2835_i2s_softc *sc)
{
	int i;

	for (i = 0; i < sc->npins && sc->gpio_dev != NULL; i++)
		GPIO_PIN_SETFLAGS(sc->gpio_dev, sc->pins[i], GPIO_PIN_INPUT);
	if (sc->pins != NULL)
		OF_prop_free(sc->pins);
	sc->pins = NULL;
}

static void
i2s_dma_cb(void *arg, bus_dma_segment_t *segs, int nseg, int error)
{

	if (error == 0)
		*(bus_addr_t *)arg = segs[0].ds_addr;
}

/*
 * The playback ring in one buffer below the DMA limit: I2S_NBLK control
 * blocks chained in a circle, then the data blocks; and a DMA channel.
 */
static int
i2s_dma_alloc(struct bcm2835_i2s_softc *sc)
{
	int error;

	error = bus_dma_tag_create(bus_get_dma_tag(sc->dev), 32, 0,
	    bcm283x_dmabus_peripheral_lowaddr(), BUS_SPACE_MAXADDR, NULL, NULL,
	    I2S_RING_BYTES, 1, I2S_RING_BYTES, 0, NULL, NULL, &sc->dma_tag);
	if (error == 0)
		error = bus_dmamem_alloc(sc->dma_tag, &sc->ring,
		    BUS_DMA_WAITOK | BUS_DMA_COHERENT | BUS_DMA_ZERO,
		    &sc->dma_map);
	if (error == 0)
		error = bus_dmamap_load(sc->dma_tag, sc->dma_map, sc->ring,
		    I2S_RING_BYTES, i2s_dma_cb, &sc->dma_pa, BUS_DMA_NOWAIT);
	if (error == 0 && sc->dma_pa == 0)
		error = ENOMEM;
	if (error != 0)
		return (error);
	sc->dma_buf = (uint8_t *)sc->ring + I2S_CB_BYTES;
	sc->cb_bus = (uint32_t)ARMC_TO_VCBUS(sc->dma_pa);
	dmaring_chain(sc->ring, I2S_NBLK, sc->cb_bus, sc->cb_bus + I2S_CB_BYTES,
	    I2S_BLKSZ, (uint32_t)ARMC_TO_VCBUS(sc->fifo_pa), I2S_DREQ_TX);
	bus_dmamap_sync(sc->dma_tag, sc->dma_map, BUS_DMASYNC_PREWRITE);
	return (dmaring_ch_alloc(&sc->dma, rman_get_bustag(sc->mem), sc->dev));
}

static void
i2s_tunable(const char *name, uint32_t *var)
{
	int v;

	if (TUNABLE_INT_FETCH(name, &v) != 0)
		*var = v;
}

static void
i2s_tunables(struct bcm2835_i2s_softc *sc)
{
	struct sysctl_ctx_list *ctx;
	struct sysctl_oid_list *tree;

	sc->cm_offset = I2S_CM_OFFSET;
	sc->cm_src = CM_SRC_PLLD;
	sc->cm_mash = 1;
	sc->cm_frac = I2S_CM_FRAC;
	i2s_tunable("hw.bcm2835_i2s.cm_offset", &sc->cm_offset);
	i2s_tunable("hw.bcm2835_i2s.clock_source", &sc->cm_src);
	i2s_tunable("hw.bcm2835_i2s.mash", &sc->cm_mash);
	i2s_tunable("hw.bcm2835_i2s.divf_scale", &sc->cm_frac);

	ctx = device_get_sysctl_ctx(sc->dev);
	tree = SYSCTL_CHILDREN(device_get_sysctl_tree(sc->dev));
	SYSCTL_ADD_U32(ctx, tree, OID_AUTO, "cm_offset", CTLFLAG_RW,
	    &sc->cm_offset, 0, "offset of the PCM clock manager CTL");
	SYSCTL_ADD_U32(ctx, tree, OID_AUTO, "clock_source", CTLFLAG_RW,
	    &sc->cm_src, 0, "clock manager source: 1 oscillator, 6 PLLD");
	SYSCTL_ADD_U32(ctx, tree, OID_AUTO, "mash", CTLFLAG_RW,
	    &sc->cm_mash, 0, "MASH stages of the divider, 0 to 3");
	SYSCTL_ADD_U32(ctx, tree, OID_AUTO, "divf_scale", CTLFLAG_RW,
	    &sc->cm_frac, 0, "DIVF value that adds 1 to the divisor");
	SYSCTL_ADD_U64(ctx, tree, OID_AUTO, "osc_hz", CTLFLAG_RD,
	    &sc->osc_hz, 0, "oscillator rate from the device tree");
	SYSCTL_ADD_ULONG(ctx, tree, OID_AUTO, "blocks", CTLFLAG_RD,
	    &sc->blocks, "DMA blocks played");
	SYSCTL_ADD_ULONG(ctx, tree, OID_AUTO, "tx_errors", CTLFLAG_RD,
	    &sc->tx_errors, "TX FIFO errors seen");
	SYSCTL_ADD_LONG(ctx, tree, OID_AUTO, "tx_error_block", CTLFLAG_RD,
	    &sc->tx_err_block, "blocks played in the last run before its "
	    "first TX error (-1: none)");
	SYSCTL_ADD_ULONG(ctx, tree, OID_AUTO, "underruns", CTLFLAG_RD,
	    &sc->underruns, "blocks the pcm buffer did not fill");
	SYSCTL_ADD_ULONG(ctx, tree, OID_AUTO, "bad_cb", CTLFLAG_RD,
	    &sc->bad_cb, "pump passes with the DMA outside the ring");
	SYSCTL_ADD_ULONG(ctx, tree, OID_AUTO, "dma_errors", CTLFLAG_RD,
	    &sc->dma_errors, "pump passes with the DMA ERROR bit set");
	SYSCTL_ADD_INT(ctx, tree, OID_AUTO, "dma_channel", CTLFLAG_RD,
	    &sc->dma.ch, 0, "DMA channel from bcm_dma");
}

static int bcm2835_i2s_detach(device_t dev);

static int
bcm2835_i2s_attach(device_t dev)
{
	struct bcm2835_i2s_softc *sc;
	int error, rid;

	sc = device_get_softc(dev);
	sc->dev = dev;
	sc->dma.ch = BCM_DMA_CH_INVALID;
	callout_init(&sc->pump, 1);
	sc->tx_err_block = -1;
	mtx_init(&sc->mtx, device_get_nameunit(dev), NULL, MTX_DEF);
	rid = 0;
	sc->mem = bus_alloc_resource_any(dev, SYS_RES_MEMORY, &rid, RF_ACTIVE);
	if (sc->mem == NULL) {
		device_printf(dev, "cannot allocate registers\n");
		bcm2835_i2s_detach(dev);
		return (ENXIO);
	}
	sc->fifo_pa = rman_get_start(sc->mem) + I2S_FIFO;
	error = i2s_map_cm(sc);
	if (error == 0)
		error = i2s_dma_alloc(sc);
	if (error != 0) {
		device_printf(dev,
		    "no clock manager window, DMA memory or DMA channel\n");
		bcm2835_i2s_detach(dev);
		return (error);
	}
	sc->link.format = I2S_FMT_I2S;
	sc->link.slot_bits = I2S_SLOT_BITS;
	sc->link.sample_bits = 16;
	sc->speed = 48000;
	i2s_pcm_off(sc);
	i2s_tunables(sc);
	i2s_test_sysctls(sc);
	i2s_pins(sc);
	OF_device_register_xref(OF_xref_from_node(ofw_bus_get_node(dev)), dev);
	if (bootverbose || !ofw_bus_status_okay(dev))
		device_printf(dev, "FIFO 0x%jx, clock manager 0x%jx, "
		    "PCM entry 0x%x, oscillator %ju Hz%s\n",
		    (uintmax_t)sc->fifo_pa, (uintmax_t)sc->cm_pa, sc->cm_offset,
		    (uintmax_t)sc->osc_hz, ofw_bus_status_okay(dev) ? "" :
		    ", node disabled (test only)");
	return (0);
}

static int
bcm2835_i2s_detach(device_t dev)
{
	struct bcm2835_i2s_softc *sc;

	sc = device_get_softc(dev);
	I2S_LOCK(sc);
	if (sc->intr != NULL) {
		/* audio_soc holds this device as its CPU side. */
		I2S_UNLOCK(sc);
		return (EBUSY);
	}
	i2s_play_stop(sc);
	if (sc->mem != NULL)
		i2s_pcm_off(sc);
	I2S_UNLOCK(sc);
	callout_drain(&sc->pump);
	dmaring_ch_free(&sc->dma);
	OF_device_unregister_xref(OF_xref_from_node(ofw_bus_get_node(dev)),
	    dev);
	i2s_pins_release(sc);
	if (sc->dma_pa != 0)
		bus_dmamap_unload(sc->dma_tag, sc->dma_map);
	if (sc->ring != NULL)
		bus_dmamem_free(sc->dma_tag, sc->ring, sc->dma_map);
	if (sc->dma_tag != NULL)
		bus_dma_tag_destroy(sc->dma_tag);
	if (sc->cm_va != NULL)
		pmap_unmapdev(sc->cm_va, sc->cm_size);
	if (sc->mem != NULL)
		bus_release_resource(dev, SYS_RES_MEMORY, 0, sc->mem);
	mtx_destroy(&sc->mtx);
	return (0);
}

static device_method_t bcm2835_i2s_methods[] = {
	DEVMETHOD(device_probe,		bcm2835_i2s_probe),
	DEVMETHOD(device_attach,	bcm2835_i2s_attach),
	DEVMETHOD(device_detach,	bcm2835_i2s_detach),
	DEVMETHOD_END
};

DEFINE_CLASS_1(bcm2835_i2s, bcm2835_i2s_driver, bcm2835_i2s_methods,
    sizeof(struct bcm2835_i2s_softc), bcm2835_i2s_dai_class);

DRIVER_MODULE(bcm2835_i2s, simplebus, bcm2835_i2s_driver, NULL, NULL);
MODULE_DEPEND(bcm2835_i2s, sound, SOUND_MINVER, SOUND_PREFVER, SOUND_MAXVER);
MODULE_VERSION(bcm2835_i2s, 1);
