#!/bin/sh
# Builds tests/pwmaudio-test.c with driver/bcm2835_pwmaudio/pwmaudio_calc.c
# under coverage, runs it, and fails when a check fails or line coverage of
# pwmaudio_calc.c is below the minimum.  The last line counts the two
# stages (unit tests, coverage) as "N of 2 passed"; a failed stage stops the
# script.  Needs gcc (or another compiler with --coverage) and gcov; no
# FreeBSD tree.  The kernel part of the module is built on the board.
#
#   sh tests/pwmaudio-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
src=$here/../driver/bcm2835_pwmaudio
build=$here/build/pwmaudio
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1

"$cc" -std=c99 -Wall -Wextra -Werror -O0 --coverage -I"$src" \
	-o "$build/pwmaudio-test" "$here/pwmaudio-test.c" "$src/pwmaudio_calc.c" ||
	exit 1

(cd "$build" && ./pwmaudio-test) || {
	echo "pwmaudio-test: unit tests failed" >&2
	exit 1
}

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
percent=$(cd "$build" && gcov -o pwmaudio-test-pwmaudio_calc.gcno \
	"$src/pwmaudio_calc.c" 2>/dev/null |
	awk '$0 ~ "^File .*pwmaudio_calc.c" { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
if [ -z "$percent" ]; then
	echo "pwmaudio-test: no coverage figure for pwmaudio_calc.c" >&2
	exit 1
fi
echo "coverage of pwmaudio_calc.c: $percent% lines (minimum $minimum%)"
awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
	echo "pwmaudio-test: coverage below minimum" >&2
	exit 1
}
echo "pwmaudio-test: unit tests and coverage: 2 of 2 passed"
