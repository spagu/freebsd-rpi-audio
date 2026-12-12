# Shared by every module in driver/: where the FreeBSD tree is and where
# the modules go.
#
# make install puts the modules in /boot/modules (DESTDIR is honoured), not
# in /boot/kernel, which belongs to the base system.

SYSDIR?=	/usr/src/sys
KMODDIR?=	/boot/modules

# driver/common: code shared by modules (the DMA ring of bcm2835_pwmaudio
# and bcm2835_i2s); a module lists the files it needs in SRCS.
.PATH:		${.CURDIR}/../common
CFLAGS+=	-I${.CURDIR}/../common
