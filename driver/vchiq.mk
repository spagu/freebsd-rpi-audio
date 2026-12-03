# Shared by both modules.
#
# The sources come from the FreeBSD tree in SYSDIR.  tools/prepare-src.sh
# copies them to driver/src and applies patches/*.patch there; SYSDIR is
# not changed.  The flags are those of the vchiq lines of
# sys/conf/files.arm64 in FreeBSD 15.1.

SYSDIR?=	/usr/src/sys

# make install puts the modules in /boot/modules (DESTDIR is honoured), not
# in /boot/kernel, which belongs to the base system.
KMODDIR?=	/boot/modules

VCHIQ_TOP=	${.CURDIR:H:H}
VCHIQ_SRC=	${.CURDIR:H}/src/sys

_VCHIQ_PREP!=	sh ${VCHIQ_TOP}/tools/prepare-src.sh ${SYSDIR} \
		    ${VCHIQ_TOP}/patches ${.CURDIR:H}/src >&2; echo ok

VCHIQ_CFLAGS=	-DUSE_VCHIQ_ARM -D__VCCOREVER__=0x04000000 \
		-I${VCHIQ_SRC}/contrib/vchiq
