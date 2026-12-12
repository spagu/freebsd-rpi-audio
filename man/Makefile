# Manual pages of the modules.
#   make install [DESTDIR=/stage]   to ${DESTDIR}/usr/local/share/man/man4
#   make deinstall [DESTDIR=/stage]

MAN=	vchiq.4 bcm2835_audio.4 bcm2835_i2s.4 bcm2835_pwmaudio.4

# The base system owns /usr/share/man; local software goes below /usr/local,
# which man(1) searches too.
MANDIR?=	/usr/local/share/man/man

.include <bsd.prog.mk>

# install(1) does not create ${DESTDIR}${MANDIR}4.
beforeinstall:
	mkdir -p ${DESTDIR}${MANDIR}4

deinstall:
	rm -f ${MAN:S,^,${DESTDIR}${MANDIR}4/,:S,$,.gz,}
.PHONY: beforeinstall deinstall
