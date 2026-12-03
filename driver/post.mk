# Included after bsd.kmod.mk by both modules.
#
# beforeinstall: install(1) does not create ${DESTDIR}${KMODDIR}, and a
#   staging DESTDIR has no /boot/modules yet.
# deinstall: bsd.kmod.mk has none; removes the module and refreshes
#   linker.hints.

beforeinstall:
	mkdir -p ${DESTDIR}${KMODDIR}

deinstall:
	rm -f ${DESTDIR}${KMODDIR}/${KMOD}.ko
	${KLDXREF_CMD} ${DESTDIR}${KMODDIR}
.PHONY: beforeinstall deinstall
