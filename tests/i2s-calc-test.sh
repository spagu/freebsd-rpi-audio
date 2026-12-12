#!/bin/sh
# Builds tests/i2s-calc-test.c with driver/bcm2835_i2s/bcm2835_i2s_calc.c
# under coverage, runs it, and fails when a check fails or line coverage of
# bcm2835_i2s_calc.c is below the minimum.  A self-check then feeds the test
# a copy of the file whose I2S data start one clock early; that copy must
# fail.  The last line counts the three stages as "N of 3 passed"; a failed
# stage stops the script.  Needs cc with --coverage and gcov; no FreeBSD
# tree (the kernel code around the file is built on the board).
#
#   sh tests/i2s-calc-test.sh
#
# Environment: CALC replaces the file under test (used by the self-check).

set -u

here=$(cd "$(dirname "$0")" && pwd)
srcDir=$here/../driver/bcm2835_i2s
calc=${CALC:-$srcDir/bcm2835_i2s_calc.c}
build=$here/build/i2s-calc${I2S_CALC_SELF:+-self}
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1
cp "$calc" "$build/bcm2835_i2s_calc.c" || exit 1

flags="-std=c99 -Wall -Wextra -Werror -O0 --coverage -I$srcDir -I$srcDir/../common"
(cd "$build" && "$cc" $flags -c bcm2835_i2s_calc.c &&
	"$cc" $flags -o i2s-calc-test "$here/i2s-calc-test.c" \
	bcm2835_i2s_calc.o) || exit 1

(cd "$build" && ./i2s-calc-test) || {
	echo "i2s-calc-test: unit tests failed" >&2
	exit 1
}
[ -n "${I2S_CALC_SELF:-}" ] && exit 0

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
percent=$(cd "$build" && gcov bcm2835_i2s_calc.c 2>/dev/null |
	awk '$0 ~ "^File .*bcm2835_i2s_calc.c" { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
if [ -z "$percent" ]; then
	echo "i2s-calc-test: no coverage figure for bcm2835_i2s_calc.c" >&2
	exit 1
fi
echo "coverage of bcm2835_i2s_calc.c: $percent% lines (minimum $minimum%)"
awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
	echo "i2s-calc-test: coverage below minimum" >&2
	exit 1
}

# Self-check, once: I2S data at clock 0 instead of 1 must fail the test.
broken=$(mktemp "${TMPDIR:-/tmp}/i2s-calc.XXXXXX") || exit 1
sed 's/fslen = slot; fsi = 1; pos1 = 1;/fslen = slot; fsi = 1; pos1 = 0;/' \
	"$calc" > "$broken"
if cmp -s "$calc" "$broken"; then
	echo "i2s-calc-test: self-check found no line to break" >&2
	rm -f "$broken"
	exit 1
fi
if I2S_CALC_SELF=1 CALC=$broken sh "$0" >/dev/null 2>&1; then
	echo "FAIL a file whose I2S data start one clock early fails"
	rm -f "$broken"
	exit 1
fi
echo "PASS a file whose I2S data start one clock early fails"
rm -f "$broken"
echo "i2s-calc-test: unit tests, coverage and self-check: 3 of 3 passed"
