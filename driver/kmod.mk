# Shared by every module: where the FreeBSD tree is and where make install
# puts the modules.  Included first by each module Makefile (through
# vchiq.mk for the VCHIQ modules).

SYSDIR?=	/usr/src/sys

# make install puts the modules in /boot/modules (DESTDIR is honoured), not
# in /boot/kernel, which belongs to the base system.
KMODDIR?=	/boot/modules
