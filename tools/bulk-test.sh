#!/bin/sh
# Runs tools/bulk-test (the /dev/vchiq bulk client) on the board and checks
# that the driver gave back what the transfers took.  The page counters are
# read before and after, every check is counted, and the end is "N of M
# passed".
#
#   bulk-test.sh [options] run|abort|probe
#
# run    the client sends bulk transfers of several sizes and start offsets
#        to the firmware echo service and compares the echo; each of its
#        runs is counted by the client ("run: N of M passed").
# abort  the client closes the service while a bulk receive is pending, a
#        number of times; the driver must release the pages it holds.
# probe  only opens the service and waits for the reply to the
#        configuration message: does the firmware answer on this name.
#
# -p profile  quick (default) or full table of sizes and offsets
# -r repeat   runs of the whole table (default 1)
# -a rounds   abort rounds (default 5)
# -s name     firmware service name, four characters (default echo)
# -t seconds  limit of one transfer (default 10)
# -x          transmit only, no echo
# -w pages    growth of wired pages allowed after the run (default 64)
#
# After the client ends, memSnapshot and memCompare (tools/memsnap.sh) judge
# the memory: no malloc type or UMA zone whose name matches "vchi" or
# "vcpagelist" may hold more in use than before, and wired pages may grow by
# at most -w.  The busdma bounce counter of the 1 GiB zone is printed.  Whether the user pages of a transfer
# lie above 1 GiB cannot be chosen from userland: a bounce count that grows
# shows that busdma copied pages through bounce pages, which it does for
# memory the VideoCore cannot reach.
#
# Build the client first (see the head of bulk-test.c); BULKTEST names it.
# Environment: BULKTEST, VMSTAT (read by memsnap.sh), SYSCTL and SLEEP replace the commands, e.g.
# by stubs in host tests.
#
# Exit status: 0 every step passed, 1 a step failed, 64 bad arguments,
# 69 the client is missing.

set -u

here=$(cd "$(dirname "$0")" && pwd)
bulktest=${BULKTEST:-$here/bulk-test}
sysctl=${SYSCTL:-sysctl}
sleep=${SLEEP:-sleep}

usage() {
	echo "usage: bulk-test.sh [-p quick|full] [-r repeat] [-a rounds] [-s name] [-t seconds] [-x] [-w pages] run|abort|probe" >&2
	exit 64
}

profile=quick
repeat=1
rounds=5
service=echo
timeout=10
txOnly=
allowance=64

while getopts p:r:a:s:t:xw: opt; do
	case $opt in
	p) profile=$OPTARG ;;
	r) repeat=$OPTARG ;;
	a) rounds=$OPTARG ;;
	s) service=$OPTARG ;;
	t) timeout=$OPTARG ;;
	x) txOnly=-x ;;
	w) allowance=$OPTARG ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
mode=$1

case $mode in
run | abort | probe) ;;
*) usage ;;
esac
case $profile in
quick | full) ;;
*) usage ;;
esac
for n in "$repeat" "$rounds" "$timeout"; do
	case $n in
	'' | 0 | *[!0-9]*) usage ;;
	esac
done
case $allowance in
'' | *[!0-9]*) usage ;;
esac
[ ${#service} -eq 4 ] || usage

if [ ! -x "$bulktest" ]; then
	echo "bulk-test.sh: $bulktest is missing; build it as described in tools/bulk-test.c" >&2
	exit 69
fi

total=0
passed=0
. "$here/memsnap.sh"
# Only the driver's own types: the default of memsnap.sh also holds sound and
# busdma names that other work on the board changes.
pattern='vchi|vcpagelist'
work=$(mktemp -d "${TMPDIR:-/tmp}/bulk-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

# step NAME COMMAND...: runs COMMAND, counts it, prints PASS or FAIL.
step() {
	name=$1
	shift
	total=$((total + 1))
	if "$@"; then
		passed=$((passed + 1))
		echo "PASS $name"
	else
		echo "FAIL $name"
	fi
}

# bounced: pages bounced so far in the busdma zone below 1 GiB, 0 without one.
bounced() {
	zone=$($sysctl hw.busdma 2>/dev/null |
	    awk '/\.lowaddr: 0x3fffffff$/ { sub(/\.lowaddr.*/, ""); print; exit }')
	count=0
	[ -n "$zone" ] && count=$($sysctl -n "$zone.total_bounced" 2>/dev/null)
	echo "${count:-0}"
}

case $mode in
run) args="-m run -p $profile -r $repeat" rounds=$repeat ;;
abort) args="-m abort -a $rounds" ;;
probe) args="-m probe" ;;
esac
beforeBounced=$(bounced)
step "memory snapshot before" memSnapshot "$work/before" "$pattern"
# shellcheck disable=SC2086
step "client $mode" "$bulktest" $args -s "$service" -t "$timeout" $txOnly
$sleep 1
step "memory snapshot after" memSnapshot "$work/after" "$pattern"
afterBounced=$(bounced)

if [ "$mode" != probe ]; then
	step "memory returned" memCompare "$work/before" "$work/after" \
	    "$allowance" "$rounds" "$rounds"
fi
echo "bounce pages used in the 1 GiB zone: $((afterBounced - beforeBounced))"

echo "$mode: $passed of $total passed"
[ $passed -eq $total ]
