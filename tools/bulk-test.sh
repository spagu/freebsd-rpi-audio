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
# After the client ends, the wired pages and the "vcpagelist" malloc type of
# the driver must be back near where they were.  The free page count is
# printed but not judged: other work on the board moves it.  The lines of "vmstat -m" and
# "vmstat -z" that name vchiq, and the busdma bounce counter of the 1 GiB
# zone, are printed before and after.  Whether the user pages of a transfer
# lie above 1 GiB cannot be chosen from userland: a bounce count that grows
# shows that busdma copied pages through bounce pages, which it does for
# memory the VideoCore cannot reach.
#
# Build the client first (see the head of bulk-test.c); BULKTEST names it.
# Environment: BULKTEST, VMSTAT, SYSCTL and SLEEP replace the commands, e.g.
# by stubs in host tests.
#
# Exit status: 0 every step passed, 1 a step failed, 64 bad arguments,
# 69 the client is missing.

set -u

here=$(cd "$(dirname "$0")" && pwd)
bulktest=${BULKTEST:-$here/bulk-test}
vmstat=${VMSTAT:-vmstat}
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

# snapshot PREFIX: sets PREFIXWired, PREFIXFree, PREFIXList (in use count of
# the vcpagelist malloc type) and PREFIXBounced (1 GiB busdma zone).
snapshot() {
	p=$1
	wired=$($vmstat -s | awk '/pages wired down$/ { print $1; exit }')
	free=$($vmstat -s | awk '/ pages free$/ { print $1; exit }')
	list=$($vmstat -m | awk '$1 == "vcpagelist" { print $2; exit }')
	zone=$($sysctl hw.busdma 2>/dev/null |
	    awk '/\.lowaddr: 0x3fffffff$/ { sub(/\.lowaddr.*/, ""); print; exit }')
	bounced=0
	[ -n "$zone" ] && bounced=$($sysctl -n "$zone.total_bounced" 2>/dev/null)
	eval "${p}Wired=\${wired:-0} ${p}Free=\${free:-0} ${p}List=\${list:-0} ${p}Bounced=\${bounced:-0}"
	echo "$p: wired $wired, free $free, vcpagelist in use ${list:-0}, bounced ${bounced:-0}"
	$vmstat -m | grep -i vchi | sed "s/^/$p vmstat -m: /"
	$vmstat -z | grep -i vchi | sed "s/^/$p vmstat -z: /"
}

# atMost VALUE LIMIT: succeeds when VALUE is at most LIMIT.
atMost() {
	[ "$1" -le "$2" ]
}

snapshot before
case $mode in
run) args="-m run -p $profile -r $repeat" ;;
abort) args="-m abort -a $rounds" ;;
probe) args="-m probe" ;;
esac
# shellcheck disable=SC2086
step "client $mode" "$bulktest" $args -s "$service" -t "$timeout" $txOnly
$sleep 1
snapshot after

if [ "$mode" != probe ]; then
	step "wired pages returned (grew by $((afterWired - beforeWired)), allowed $allowance)" \
	    atMost $((afterWired - beforeWired)) "$allowance"
	step "vcpagelist in use returned (grew by $((afterList - beforeList)))" \
	    atMost $((afterList - beforeList)) 0
fi
echo "bounce pages used in the 1 GiB zone: $((afterBounced - beforeBounced))"

echo "$mode: $passed of $total passed"
[ $passed -eq $total ]
