#!/bin/sh
# Builds tests/bulk-test-test.c with tools/bulk-test-lib.c,
# tools/bulk-test-args.c and tools/bulk-test-wait.c under coverage, runs it,
# and fails when line coverage of any of them is below the minimum.  Needs gcc (or another compiler with --coverage) and gcov.
# The /dev/vchiq calls (bulk-test.c, bulk-test-vchiq.c, bulk-test-completion.c, bulk-test-run.c,
# bulk-test-abort.c) are built on the board.
#
#   sh tests/bulk-test-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
root=$here/..
build=$here/build/bulk-test
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1

"$cc" -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O0 --coverage \
	-pthread -o "$build/bulk-test-test" "$here/bulk-test-test.c" \
	"$here/bulk-test-test-parse.c" "$here/bulk-test-test-data.c" \
	"$here/bulk-test-test-wait.c" "$root/tools/bulk-test-wait.c" \
	"$root/tools/bulk-test-lib.c" "$root/tools/bulk-test-args.c" || exit 1

(cd "$build" && ./bulk-test-test) || {
	echo "bulk-test-test: unit tests failed" >&2
	exit 1
}

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
for unit in lib args wait; do
	percent=$(cd "$build" && gcov -o "bulk-test-test-bulk-test-$unit.gcno" "$root/tools/bulk-test-$unit.c" 2>/dev/null |
		awk -v f="bulk-test-$unit.c" '$0 ~ "^File .*" f { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
	if [ -z "$percent" ]; then
		echo "bulk-test-test: no coverage figure for bulk-test-$unit.c" >&2
		exit 1
	fi
	echo "coverage of tools/bulk-test-$unit.c: $percent% lines (minimum $minimum%)"
	awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
		echo "bulk-test-test: coverage below minimum" >&2
		exit 1
	}
done
