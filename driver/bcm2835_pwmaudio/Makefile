# bcm2835_pwmaudio.ko: pcm playback on the Pi 3 B jack through the PWM
# block and DMA, without the firmware.  Our own sources (this directory);
# headers and the kernel functions it calls come from SYSDIR and GENERIC.

.include "../common.mk"

KMOD=	bcm2835_pwmaudio
SRCS=	bcm2835_pwmaudio.c pwmaudio_play.c pwmaudio_mixer.c pwmaudio_calc.c \
	bcm_cm.c bcm_dmaring.c bcm_dmaring_ch.c
SRCS+=	bus_if.h device_if.h ofw_bus_if.h channel_if.h mixer_if.h

.include <bsd.kmod.mk>

.include "../post.mk"
