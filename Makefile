# One file for both makes.  GNU make on the host runs the tests; BSD make
# on the board builds and installs.  Only portable syntax is used here, the
# BSD-specific work is in driver/ and man/.
#
#   make test                      host tests (the default target)
#   make all                       board: build the modules (SYSDIR=/usr/src/sys)
#   make install [DESTDIR=/stage]  board: modules to /boot/modules, man pages
#                                  to /usr/local/share/man
#   make deinstall [DESTDIR=...]   board: remove what install put there
#   make clean                     board: remove build output

test:
	sh tests/prepare-src-test.sh
	sh tests/melody-test.sh
	sh tests/play-test-test.sh
	sh tests/cycle-test-test.sh
	sh tests/memsnap-test.sh
	sh tests/boot-check-test.sh
	sh tests/bulk-test-test.sh
	sh tests/bulk-test-script-test.sh
	sh tests/bulk-probe-test.sh
	sh tests/i2s-calc-test.sh
	sh tests/i2s-test-test.sh
	sh tests/pwmaudio-test.sh
	sh tests/dmaring-test.sh
	sh tests/sysctl-docs-test.sh

all install deinstall clean:
	cd driver && ${MAKE} $@
	cd man && ${MAKE} $@

.PHONY: test all install deinstall clean
