PORTNAME=	freebsd-rpi-audio-kmod
DISTVERSION=	0.0.20261211
CATEGORIES=	audio

MAINTAINER=	spagu@users.noreply.github.com
COMMENT=	VCHIQ transport and bcm2835_audio sound driver for Raspberry Pi boards
WWW=		https://github.com/spagu/freebsd-rpi-audio

LICENSE=	BSD2CLAUSE
LICENSE_FILE=	${WRKSRC}/LICENSE

ONLY_FOR_ARCHS=	aarch64
ONLY_FOR_ARCHS_REASON=	the VideoCore firmware interface exists on Raspberry Pi boards (arm64)

USES=		kmod

USE_GITHUB=	yes
GH_ACCOUNT=	spagu
GH_PROJECT=	freebsd-rpi-audio
GH_TAGNAME=	d0dac9c022b92b7c285118972b55f67d59001d1b

# Builds from sys/contrib/vchiq of SRC_BASE with the patches of the project.
ALL_TARGET=	all
# The top Makefile runs "cd driver && make" and then a second "cd" on the next
# line; under make -j one shell runs the whole recipe, so the second cd misses.
MAKE_JOBS_UNSAFE=	yes

do-install:
	${INSTALL_KLD} ${WRKSRC}/driver/vchiq/vchiq.ko \
		${WRKSRC}/driver/bcm2835_audio/bcm2835_audio.ko ${STAGEDIR}${KMODDIR}/

.include <bsd.port.mk>
