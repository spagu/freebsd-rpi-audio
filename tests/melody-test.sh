#!/bin/sh
# Builds tests/melody-test.c with tools/melody-synth.c under coverage, runs
# it, and fails when line coverage of melody-synth.c is below the minimum.
# Needs gcc (or another compiler with --coverage) and gcov.  tools/melody.c
# holds only device I/O and is built on the board, not here.
#
#   sh tests/melody-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
root=$here/..
build=$here/build/melody
cc=${CC:-cc}
minimum=98

rm -rf "$build"
mkdir -p "$build" || exit 1

"$cc" -std=c99 -D_DEFAULT_SOURCE -Wall -Wextra -Werror -O0 --coverage \
	-o "$build/melody-test" "$here/melody-test.c" "$here/melody-test-util.c" \
	"$here/melody-test-synth.c" "$here/melody-test-parse.c" \
	"$root/tools/melody-synth.c" -lm ||
	exit 1

(cd "$build" && ./melody-test) || {
	echo "melody-test: unit tests failed" >&2
	exit 1
}

# gcov prints "Lines executed:NN.NN% of N" right after the File line.
percent=$(cd "$build" && gcov -o melody-test-melody-synth.gcno "$root/tools/melody-synth.c" 2>/dev/null |
	awk '/^File .*melody-synth\.c/ { getline; sub(/.*executed:/, ""); sub(/%.*/, ""); print; exit }')
if [ -z "$percent" ]; then
	echo "melody-test: no coverage figure for melody-synth.c" >&2
	exit 1
fi
echo "coverage of tools/melody-synth.c: $percent% lines (minimum $minimum%)"
awk -v p="$percent" -v m="$minimum" 'BEGIN { exit (p + 0 >= m + 0) ? 0 : 1 }' || {
	echo "melody-test: coverage below minimum" >&2
	exit 1
}
