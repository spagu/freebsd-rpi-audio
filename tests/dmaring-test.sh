#!/bin/sh
# Builds tests/dmaring-test.c with driver/common/bcm_dmaring.c
# under coverage, runs it, and fails when a check fails or line coverage of
# bcm_dmaring.c is below the minimum.  The last line counts the two
# stages (unit tests, coverage) as "N of 2 passed"; a failed stage stops the
# script.  Needs gcc (or another compiler with --coverage) and gcov; no
# FreeBSD tree.  The kernel part of the module is built on the board.
#
#   sh tests/dmaring-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
src=$here/../driver/common
build=$here/build/dmaring
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1

"$cc" -std=c99 -Wall -Wextra -Werror -O0 --coverage -I"$src" \
	-o "$build/dmaring-test" "$here/dmaring-test.c" "$src/bcm_dmaring.c" ||
	exit 1

(cd "$build" && ./dmaring-test) || {
	echo "dmaring-test: unit tests failed" >&2
	exit 1
}

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
percent=$(cd "$build" && gcov -o dmaring-test-bcm_dmaring.gcno \
	"$src/bcm_dmaring.c" 2>/dev/null |
	awk '$0 ~ "^File .*bcm_dmaring.c" { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
if [ -z "$percent" ]; then
	echo "dmaring-test: no coverage figure for bcm_dmaring.c" >&2
	exit 1
fi
echo "coverage of bcm_dmaring.c: $percent% lines (minimum $minimum%)"
awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
	echo "dmaring-test: coverage below minimum" >&2
	exit 1
}
echo "dmaring-test: unit tests and coverage: 2 of 2 passed"
