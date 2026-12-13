PORTNAME=	freebsd-rpi-audio-kmod
DISTVERSIONPREFIX=	v
DISTVERSION=	0.3.0
CATEGORIES=	audio

MAINTAINER=	spagu@users.noreply.github.com
COMMENT=	Sound drivers for Raspberry Pi boards: VCHIQ audio, I2S and PWM
WWW=		https://github.com/spagu/freebsd-rpi-audio

LICENSE=	BSD2CLAUSE
LICENSE_FILE=	${WRKSRC}/LICENSE

ONLY_FOR_ARCHS=	aarch64
ONLY_FOR_ARCHS_REASON=	the VideoCore firmware interface exists on Raspberry Pi boards (arm64)

USES=		kmod

USE_GITHUB=	yes
GH_ACCOUNT=	spagu
GH_PROJECT=	freebsd-rpi-audio

# Builds from sys/contrib/vchiq of SRC_BASE with the patches of the project.
ALL_TARGET=	all
# The top Makefile runs "cd driver && make" and then a second "cd" on the next
# line; under make -j one shell runs the whole recipe, so the second cd misses.
MAKE_JOBS_UNSAFE=	yes

do-install:
	${INSTALL_KLD} ${WRKSRC}/driver/vchiq/vchiq.ko \
		${WRKSRC}/driver/bcm2835_audio/bcm2835_audio.ko \
		${WRKSRC}/driver/bcm2835_i2s/bcm2835_i2s.ko \
		${WRKSRC}/driver/bcm2835_pwmaudio/bcm2835_pwmaudio.ko \
		${STAGEDIR}${KMODDIR}/
	${INSTALL_MAN} ${WRKSRC}/man/vchiq.4 \
		${WRKSRC}/man/bcm2835_audio.4 \
		${WRKSRC}/man/bcm2835_i2s.4 \
		${WRKSRC}/man/bcm2835_pwmaudio.4 \
		${STAGEDIR}${PREFIX}/share/man/man4/

.include <bsd.port.mk>
