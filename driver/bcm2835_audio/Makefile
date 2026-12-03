# bcm2835_audio.ko: the pcm driver on top of vchiq, built from
# sys/arm/broadcom/bcm2835/bcm2835_audio.c of the FreeBSD tree.

.include "../vchiq.mk"

.PATH: ${VCHIQ_SRC}/arm/broadcom/bcm2835

KMOD=	bcm2835_audio
SRCS=	bcm2835_audio.c
SRCS+=	bus_if.h device_if.h channel_if.h mixer_if.h

CFLAGS+=	${VCHIQ_CFLAGS}

.include <bsd.kmod.mk>

.include "../post.mk"
