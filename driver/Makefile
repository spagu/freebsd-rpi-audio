# Builds the modules from the FreeBSD source tree on the board.
#   make                         (SYSDIR defaults to /usr/src/sys)
#   make SYSDIR=/path/to/sys
#   make install   [DESTDIR=/stage]   modules to ${DESTDIR}/boot/modules
#   make deinstall [DESTDIR=/stage]

SUBDIR=	vchiq bcm2835_audio bcm2835_i2s bcm2835_pwmaudio
SUBDIR_TARGETS+=	deinstall

.include <bsd.subdir.mk>
