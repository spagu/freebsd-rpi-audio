/*-
 * SPDX-License-Identifier: BSD-2-Clause
 *
 * Copyright (c) 2026 spagu
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the conditions of the
 * BSD 2-Clause License in the LICENSE file of this repository are met.
 */

/*
 * The clock manager window (bcm_cm.h).  Sequences follow BCM2835 ARM
 * Peripherals 6.3: do not change a generator while BUSY, set source and
 * divider before ENAB.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/bus.h>

#include <vm/vm.h>
#include <vm/pmap.h>

#include <dev/ofw/openfirm.h>
#include <dev/ofw/ofw_bus.h>
#include <dev/ofw/ofw_bus_subr.h>
#include <dev/ofw/ofw_subr.h>

#include "bcm_cm.h"

#define	CM_WAIT_STEPS		100	/* of 100 us: 10 ms */

/*
 * Maps the window of the clock controller that the first `clocks' entry
 * of dev's node names; that controller's own first `clocks' entry is the
 * oscillator, and its compatible string tells the PLLD rate.  No resource
 * is allocated: bcm2835_clkman holds it.
 */
int
bcm_cm_map(device_t dev, struct bcm_cm *cm)
{
	phandle_t node, osc;
	pcell_t xref, hz;
	bus_addr_t pa;
	bus_size_t size;

	cm->va = NULL;
	if (OF_getencprop(ofw_bus_get_node(dev), "clocks", &xref,
	    sizeof(xref)) <= 0)
		return (ENXIO);
	node = OF_node_from_xref(xref);
	if (ofw_reg_to_paddr(node, 0, &pa, &size, NULL) != 0)
		return (ENXIO);
	if (OF_getencprop(node, "clocks", &xref, sizeof(xref)) > 0) {
		osc = OF_node_from_xref(xref);
		if (OF_getencprop(osc, "clock-frequency", &hz,
		    sizeof(hz)) > 0)
			cm->osc_hz = hz;
	}
	cm->plld_hz = ofw_bus_node_is_compatible(node,
	    "brcm,bcm2711-cprman") ? CM_PLLD_BCM2711_HZ : CM_PLLD_HZ;
	cm->pa = pa;
	cm->size = size;
	cm->va = pmap_mapdev(pa, size);
	return (0);
}

void
bcm_cm_unmap(struct bcm_cm *cm)
{

	if (cm->va != NULL)
		pmap_unmapdev(cm->va, cm->size);
	cm->va = NULL;
}

/* Non-zero when off names a CTL/DIV pair inside the mapped window. */
int
bcm_cm_has(const struct bcm_cm *cm, uint32_t off)
{

	return (cm->va != NULL && off % 8 == 0 && off + 8 <= cm->size);
}

uint32_t
bcm_cm_read(const struct bcm_cm *cm, uint32_t off)
{

	return (*(volatile uint32_t *)((uint8_t *)cm->va + off));
}

void
bcm_cm_write(const struct bcm_cm *cm, uint32_t off, uint32_t v)
{

	*(volatile uint32_t *)((uint8_t *)cm->va + off) = v;
}

/* Waits for BUSY of entry off to read busy (0 or 1); 0 when it did. */
static int
bcm_cm_wait(const struct bcm_cm *cm, uint32_t off, int busy)
{
	int i;

	for (i = 0; i < CM_WAIT_STEPS; i++) {
		if (((bcm_cm_read(cm, off) & CM_CTL_BUSY) != 0) == busy)
			return (0);
		DELAY(100);
	}
	return (ETIMEDOUT);
}

/*
 * Clears ENAB of entry off, source and MASH kept, and waits until the
 * generator idles: 0 when it did, ETIMEDOUT when it stayed busy.
 */
int
bcm_cm_stop(const struct bcm_cm *cm, uint32_t off)
{
	uint32_t ctl;

	ctl = bcm_cm_read(cm, off) & CM_VALUE_MASK & ~CM_CTL_ENAB;
	bcm_cm_write(cm, off, CM_PASSWD | ctl);
	return (bcm_cm_wait(cm, off, 0));
}

/*
 * Sets entry off to the CTL and DIV values ctl and div (password bits
 * ignored): stop, divider, source and MASH, then ENAB if ctl has it and a
 * wait for BUSY.  Also puts back an entry saved with bcm_cm_read().
 * ETIMEDOUT when the generator did not start (ENAB set) or did not stop
 * (ENAB clear), else 0.
 */
int
bcm_cm_set(const struct bcm_cm *cm, uint32_t off, uint32_t ctl,
    uint32_t div)
{
	int error;

	error = bcm_cm_stop(cm, off);
	ctl &= CM_VALUE_MASK & ~CM_CTL_BUSY;
	bcm_cm_write(cm, off + 4, CM_PASSWD | (div & CM_VALUE_MASK));
	bcm_cm_write(cm, off, CM_PASSWD | (ctl & ~CM_CTL_ENAB));
	if ((ctl & CM_CTL_ENAB) == 0)
		return (error);
	bcm_cm_write(cm, off, CM_PASSWD | ctl);
	return (bcm_cm_wait(cm, off, 1));
}
