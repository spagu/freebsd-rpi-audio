# bcm2835_i2s.ko: PCM/I2S driver with DMA, our own code (no file of the
# FreeBSD tree is copied or patched); built against SYSDIR.

.include "../common.mk"

KMOD=	bcm2835_i2s
SRCS=	bcm2835_i2s.c \
	bcm_dmaring.c \
	bcm_dmaring_ch.c \
	bcm2835_i2s_calc.c \
	bcm2835_i2s_dai.c \
	bcm2835_i2s_hw.c \
	bcm2835_i2s_test.c
SRCS+=	bus_if.h device_if.h ofw_bus_if.h gpio_if.h fdt_pinctrl_if.h \
	audio_dai_if.h channel_if.h mixer_if.h feeder_if.h opt_platform.h

.include <bsd.kmod.mk>

.include "../post.mk"
