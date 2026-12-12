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
# -p profile  quick (default), full, or aligned table of sizes and offsets;
#             aligned has only starts and lengths that are multiples of 64
# -o offset   one start offset (0 to 4095) for every size; with aligned a
#             multiple of 64
# -r repeat   runs of the whole table (default 1)
# -a rounds   abort rounds (default 5)
# -s name     firmware service name, four characters (default echo)
# -t seconds  limit of one transfer (default 10)
# -x          transmit only, no echo
# -w pages    growth of wired pages allowed after the run (default 64)
# -c warmups  unmeasured warm-up runs before the first snapshot (default 1,
#             0 switches them off); run mode warms up with one quick run,
#             abort mode with one abort round, probe mode not at all
#
# Why a warm-up: the first bulk transfer after boot makes busdma grow its
# bounce pool once (up to 4096 pages, never freed), which shows as thousands
# of wired pages and is not a leak.  The warm-up takes that growth before
# the memory is measured.  Its result is printed and not counted.
#
# After the client ends, memSnapshot and memCompare (tools/memsnap.sh) judge
# the memory: no malloc type or UMA zone whose name matches "vchi" or
# "vcpagelist" may hold more in use than before, and wired pages may grow by
# at most -w.  The busdma bounce counter of the zone of the data tag is
# printed: the 1 GiB zone, or with a lower hw.vchiq.bulk_lowaddr the zone with
# that lowaddr (the sysctl is read).  Whether the user pages of a transfer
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
	echo "usage: bulk-test.sh [-p quick|full|aligned] [-o offset] [-r repeat] [-a rounds] [-s name] [-t seconds] [-x] [-w pages] [-c warmups] run|abort|probe" >&2
	exit 64
}

profile=quick
repeat=1
rounds=5
service=echo
timeout=10
txOnly=
allowance=64
warmups=1
offsetArgs=

while getopts p:o:r:a:s:t:xw:c: opt; do
	case $opt in
	p) profile=$OPTARG ;;
	o) offsetArgs="-o $OPTARG" ; offset=$OPTARG ;;
	r) repeat=$OPTARG ;;
	a) rounds=$OPTARG ;;
	s) service=$OPTARG ;;
	t) timeout=$OPTARG ;;
	x) txOnly=-x ;;
	w) allowance=$OPTARG ;;
	c) warmups=$OPTARG ;;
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
quick | full | aligned) ;;
*) usage ;;
esac
for n in "$repeat" "$rounds" "$timeout"; do
	case $n in
	'' | 0 | *[!0-9]*) usage ;;
	esac
done
case ${offset-0} in
'' | *[!0-9]*) usage ;;
esac
[ "${offset-0}" -lt 4096 ] || usage
[ "$profile" != aligned ] || [ $((${offset-0} % 64)) -eq 0 ] || usage
case $warmups in
'' | *[!0-9]*) usage ;;
esac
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

# dataLowaddr: the limit of the bulk data tag as 0x hex, the text busdma
# prints in hw.busdma.zoneN.lowaddr: hw.vchiq.bulk_lowaddr when the sysctl
# can be read, else the driver's default 0x3fffffff.
dataLowaddr() {
	value=$($sysctl -n hw.vchiq.bulk_lowaddr 2>/dev/null)
	case $value in
	'' | *[!0-9]*) echo 0x3fffffff ;;
	*) printf '0x%x\n' "$value" ;;
	esac
}

# zoneCounter NAME: counter NAME of the busdma zone whose lowaddr is
# $dataLimit, empty without the zone or the counter.
zoneCounter() {
	zone=$($sysctl hw.busdma 2>/dev/null |
	    awk -v limit="$dataLimit" \
	    'index($0, ".lowaddr: " limit) && substr($0, length($0) - length(limit) + 1) == limit {
		sub(/\.lowaddr.*/, ""); print; exit }')
	[ -n "$zone" ] && $sysctl -n "$zone.$1" 2>/dev/null
}

# bounced: pages bounced so far in that zone, 0 without one.
bounced() {
	count=$(zoneCounter total_bounced)
	echo "${count:-0}"
}

# warmUp: unmeasured client runs that let busdma grow its bounce pool.
warmUp() {
	[ "$mode" = probe ] && return 0
	[ "$warmups" -eq 0 ] && return 0
	case $mode in
	run) warmArgs="-m run -p quick -r 1" ;;
	abort) warmArgs="-m abort -a 1" ;;
	esac
	i=0
	failed=0
	while [ $i -lt "$warmups" ]; do
		i=$((i + 1))
		# shellcheck disable=SC2086
		"$bulktest" $warmArgs -s "$service" -t "$timeout" $txOnly >/dev/null 2>&1 ||
		    failed=1
	done
	if [ $failed -eq 0 ]; then
		echo "warm-up $warmups of $warmups: ok"
	else
		echo "warm-up $warmups of $warmups: failed"
	fi
}

case $mode in
run) args="-m run -p $profile -r $repeat $offsetArgs" rounds=$repeat ;;
abort) args="-m abort -a $rounds" ;;
probe) args="-m probe" ;;
esac
dataLimit=$(dataLowaddr)
if [ "$dataLimit" = 0x3fffffff ]; then
	zoneName="the 1 GiB zone"
else
	zoneName="the zone with lowaddr $dataLimit"
fi
warmUp
beforeBounced=$(bounced)
beforePool=$(zoneCounter total_bpages)
step "memory snapshot before" memSnapshot "$work/before" "$pattern"
# shellcheck disable=SC2086
step "client $mode" "$bulktest" $args -s "$service" -t "$timeout" $txOnly
$sleep 1
step "memory snapshot after" memSnapshot "$work/after" "$pattern"
afterBounced=$(bounced)
afterPool=$(zoneCounter total_bpages)

if [ "$mode" != probe ]; then
	step "memory returned" memCompare "$work/before" "$work/after" \
	    "$allowance" "$rounds" "$rounds"
fi
echo "bounce pages used in $zoneName: $((afterBounced - beforeBounced))"
[ -n "$beforePool" ] && [ -n "$afterPool" ] &&
    echo "bounce pool pages of $zoneName: $beforePool before, $afterPool after"

echo "$mode: $passed of $total passed"
[ $passed -eq $total ]
