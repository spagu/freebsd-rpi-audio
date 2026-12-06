#!/bin/sh
# Takes the bulk_debug 3 probe helpers out of patches/0004 (the added lines
# between "bulk probe helpers: begin" and "bulk probe helpers: end"),
# builds tests/bulk-probe-test.c with them under coverage, runs it, and
# fails when a check fails or line coverage of the helpers is below the
# minimum.  The last line counts the three stages (unit tests, coverage,
# self-check) as "N of 3 passed"; a failed stage stops the script.  Needs gcc (or another compiler with --coverage) and gcov; no
# FreeBSD tree.  The kernel code around the helpers is built on the board.
#
#   sh tests/bulk-probe-test.sh
#
# Environment: PATCH replaces the patch (used by the self-check at the end,
# which feeds the test a patch whose helpers decode wrongly).

set -u

here=$(cd "$(dirname "$0")" && pwd)
patch=${PATCH:-$here/../patches/0004-vchiq-bulk.patch}
build=$here/build/bulk-probe${BULK_PROBE_SELF:+-self}
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1

sed -n '/^+\/\* bulk probe helpers: begin \*\/$/,/^+\/\* bulk probe helpers: end \*\/$/s/^+//p' \
    "$patch" > "$build/bulk-probe-helpers.c"
if ! grep -q 'bulk probe helpers: end' "$build/bulk-probe-helpers.c"; then
	echo "bulk-probe-test: no probe helpers in $patch" >&2
	exit 1
fi

"$cc" -std=c99 -Wall -Wextra -Werror -O0 --coverage -I"$build" \
	-o "$build/bulk-probe-test" "$here/bulk-probe-test.c" || exit 1

(cd "$build" && ./bulk-probe-test) || {
	echo "bulk-probe-test: unit tests failed" >&2
	exit 1
}
[ -n "${BULK_PROBE_SELF:-}" ] && exit 0

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
percent=$(cd "$build" && gcov -o bulk-probe-test.gcno \
	"$here/bulk-probe-test.c" 2>/dev/null |
	awk '$0 ~ "^File .*bulk-probe-helpers.c" { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
if [ -z "$percent" ]; then
	echo "bulk-probe-test: no coverage figure for the helpers" >&2
	exit 1
fi
echo "coverage of the probe helpers: $percent% lines (minimum $minimum%)"
awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
	echo "bulk-probe-test: coverage below minimum" >&2
	exit 1
}

# Self-check, once: helpers that decode one byte off must fail the test.
broken=$(mktemp "${TMPDIR:-/tmp}/bulk-probe-patch.XXXXXX") || exit 1
sed 's/^+\(.*r\[n\] = w\[n\] - i\);$/+\1 + 1;/' "$patch" > "$broken"
if cmp -s "$patch" "$broken"; then
	echo "bulk-probe-test: self-check found no line to break" >&2
	rm -f "$broken"
	exit 1
fi
if BULK_PROBE_SELF=1 PATCH=$broken sh "$0" >/dev/null 2>&1; then
	echo "FAIL a patch whose decode is one byte off fails"
	rm -f "$broken"
	exit 1
fi
echo "PASS a patch whose decode is one byte off fails"
rm -f "$broken"
echo "bulk-probe-test: unit tests, coverage and self-check: 3 of 3 passed"
