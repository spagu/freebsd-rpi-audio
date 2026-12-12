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
 * rate and sample to FIFO word conversion (BCM2835 ARM Peripherals,
 * chapter 9).  The DMA ring is in driver/common/bcm_dmaring.h.
 * tests/pwmaudio-test.sh builds this file on the host.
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

/* Smallest range accepted: 8 bits of resolution. */
#define	PWMAUDIO_RANGE_MIN	256

uint32_t	pwmaudio_range(uint32_t clock_hz, uint32_t rate);
uint32_t	pwmaudio_rate(uint32_t clock_hz, uint32_t range);
uint32_t	pwmaudio_word(int16_t sample, uint32_t range);
void		pwmaudio_convert(uint32_t *dst, const int16_t *src, size_t n,
		    uint32_t range);
void		pwmaudio_silence(uint32_t *dst, size_t n, uint32_t range);
void		pwmaudio_ramp(uint32_t *dst, size_t frames, uint32_t range,
		    int up);

#endif /* _PWMAUDIO_CALC_H_ */
