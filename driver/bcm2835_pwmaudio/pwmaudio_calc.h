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
 * Kernel-independent parts of bcm2835_pwmaudio: PWM range for a sample
 * rate, sample to FIFO word conversion, and the cyclic chain of DMA
 * control blocks.  Register layouts are those of BCM2835 ARM Peripherals,
 * chapter 4 (DMA) and chapter 9 (PWM).  tests/pwmaudio-test.sh builds this
 * file on the host.
 */

#ifndef _PWMAUDIO_CALC_H_
#define	_PWMAUDIO_CALC_H_

#ifdef _KERNEL
#include <sys/types.h>
#else
#include <stddef.h>
#include <stdint.h>
#endif

/* Peripheral DREQ of the PWM block (BCM2835 ARM Peripherals 4.2.1.3). */
#define	PWMAUDIO_DREQ_PWM	5

/* Transfer information bits of a control block (4.2.1.2, TI). */
#define	PWMAUDIO_TI_WAIT_RESP	(1u << 3)
#define	PWMAUDIO_TI_DEST_DREQ	(1u << 6)
#define	PWMAUDIO_TI_SRC_INC	(1u << 8)
#define	PWMAUDIO_TI_PERMAP_SHIFT 16

/* Smallest range accepted: 8 bits of resolution. */
#define	PWMAUDIO_RANGE_MIN	256

/* One DMA control block: 8 words, 32-byte aligned (4.2.1.1). */
struct pwmaudio_cb {
	uint32_t	ti;
	uint32_t	src;
	uint32_t	dst;
	uint32_t	len;
	uint32_t	stride;
	uint32_t	next;
	uint32_t	pad[2];
};

uint32_t	pwmaudio_range(uint32_t clock_hz, uint32_t rate);
uint32_t	pwmaudio_rate(uint32_t clock_hz, uint32_t range);
uint32_t	pwmaudio_word(int16_t sample, uint32_t range);
void		pwmaudio_convert(uint32_t *dst, const int16_t *src, size_t n,
		    uint32_t range);
void		pwmaudio_silence(uint32_t *dst, size_t n, uint32_t range);
uint32_t	pwmaudio_ti(void);
void		pwmaudio_chain(struct pwmaudio_cb *cb, unsigned int n,
		    uint32_t cb_bus, uint32_t data_bus, uint32_t period_bytes,
		    uint32_t fifo_bus);
int		pwmaudio_cb_index(uint32_t conblk, uint32_t cb_bus,
		    unsigned int n);
unsigned int	pwmaudio_to_fill(unsigned int play, unsigned int next_fill,
		    unsigned int n);

#endif /* _PWMAUDIO_CALC_H_ */
