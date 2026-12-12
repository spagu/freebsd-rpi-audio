# vchiq.ko: the VCHIQ transport to the VideoCore firmware,
# built from sys/contrib/vchiq of the FreeBSD tree with patches/ applied.

.include "../vchiq.mk"

VCHIQ_DIR=	${VCHIQ_SRC}/contrib/vchiq/interface

.PATH: ${VCHIQ_DIR}/compat ${VCHIQ_DIR}/vchiq_arm

KMOD=	vchiq
SRCS=	vchi_bsd.c \
	vchiq_2835_arm.c \
	vchiq_arm.c \
	vchiq_connected.c \
	vchiq_core.c \
	vchiq_kern_lib.c \
	vchiq_kmod.c \
	vchiq_shim.c \
	vchiq_util.c
# vnode_if.h: sys/mount.h of FreeBSD 15.2 includes sys/vnode.h (vchi_bsd.c).
SRCS+=	bus_if.h device_if.h mbox_if.h ofw_bus_if.h opt_platform.h vnode_if.h

CFLAGS+=	${VCHIQ_CFLAGS}

# Per-file flags as in files.arm64.
CWARNFLAGS.vchiq_2835_arm.c+=	-Wno-unused
CWARNFLAGS.vchiq_arm.c+=	-Wno-unused ${NO_WDEFAULT_CONST_INIT_FIELD_UNSAFE}

.include <bsd.kmod.mk>

.include "../post.mk"
