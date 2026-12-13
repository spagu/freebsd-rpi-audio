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
 * The clock manager (CPRMAN) window, shared by bcm2835_i2s and
 * bcm2835_pwmaudio.  bcm2835_clkman owns the window's resource and offers
 * only an integer divider on PLLD, so a driver that needs a fractional
 * divider or must put an entry back as it found it maps the window itself
 * and goes through these calls.  Every entry is a CTL/DIV pair with the
 * same layout: BCM2835 ARM Peripherals 6.3.
 *
 * The bit names are visible to host code (the i2s calculations are
 * host-tested); the rest is kernel only (bcm_cm.c).
 */

#ifndef _BCM_CM_H_
#define	_BCM_CM_H_

#ifdef _KERNEL
#include <sys/param.h>
#include <sys/bus.h>
#else
#include <stdint.h>
#endif

/* CTL/DIV fields (6.3); writes need the password in the top byte. */
#define	CM_PASSWD		0x5a000000u
#define	CM_VALUE_MASK		0x00ffffffu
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
/*
 * PLLD as source 6 gives it: 500 MHz on BCM2835/6/7 (bcm2835_clkman.c);
 * the Pi 4 (BCM2711) clocked the PCM block 1.5 times faster than 500 MHz
 * predicts at every rate, so its PLLD runs at 750 MHz.
 */
#define	CM_PLLD_HZ		500000000u
#define	CM_PLLD_BCM2711_HZ	750000000u

/* Entries used here (CTL offsets; DIV is CTL + 4). */
#define	CM_PCMCTL		0x98
#define	CM_PWMCTL		0xa0

#ifdef _KERNEL
struct bcm_cm {
	vm_paddr_t	pa;
	vm_size_t	size;
	void		*va;		/* NULL when not mapped */
	uint64_t	osc_hz;		/* oscillator, from the DT; 0 unknown */
	uint64_t	plld_hz;	/* PLLD, by the controller's compatible */
};

int		bcm_cm_map(device_t dev, struct bcm_cm *cm);
void		bcm_cm_unmap(struct bcm_cm *cm);
int		bcm_cm_has(const struct bcm_cm *cm, uint32_t off);
uint32_t	bcm_cm_read(const struct bcm_cm *cm, uint32_t off);
void		bcm_cm_write(const struct bcm_cm *cm, uint32_t off,
		    uint32_t v);
int		bcm_cm_stop(const struct bcm_cm *cm, uint32_t off);
int		bcm_cm_set(const struct bcm_cm *cm, uint32_t off, uint32_t ctl,
		    uint32_t div);
#endif /* _KERNEL */

#endif /* _BCM_CM_H_ */
