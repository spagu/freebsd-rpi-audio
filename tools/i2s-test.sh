#!/bin/sh
# Runs the test sysctls of bcm2835_i2s (loaded and attached as unit U) and
# judges every run from its result line.  Run as root on the board.
#
#   sh tools/i2s-test.sh [-u U] [-n RUNS] [-r RATE] selftest
#       RUNS of selftest 1 (SYNC, FIFO, polled TX and RX rates) and RUNS of
#       selftest 3 (DMA ring, 24 blocks or more).  Needs no wiring.
#   sh tools/i2s-test.sh [-u U] [-n RUNS] [-r RATE] loopback
#       RUNS of selftest 2.  Needs a jumper from header pin 40 (GPIO21,
#       PCM_DOUT) to header pin 38 (GPIO20, PCM_DIN).
#
# A run of selftest 1 passes when TX and RX rates are within 0.5 % of the
# rate the clock gives and neither FIFO latched an error; selftest 3 when
# the DMA block rate is within 10 % (one block in 24 is 4 %) and no TX
# error was counted; selftest 2 when every word received equals the
# pattern and at least one was received.  Prints one
# line per run and "i2s-test: N of M runs passed"; exit status 0 only if
# all passed.  SYSCTL replaces sysctl(8) (host tests).

set -u

sysctlCmd=${SYSCTL:-sysctl}
unit=0
runs=5
rate=48000

usage() {
	echo "usage: i2s-test.sh [-u unit] [-n runs] [-r rate] selftest|loopback" >&2
	exit 2
}

while getopts u:n:r: opt; do
	case $opt in
	u) unit=$OPTARG ;;
	n) runs=$OPTARG ;;
	r) rate=$OPTARG ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
mode=$1
case $mode in selftest|loopback) ;; *) usage ;; esac
case "$unit$runs$rate" in *[!0-9]*|'') usage ;; esac

node=dev.bcm2835_i2s.$unit
total=0
passed=0

# judge LINE: exit 0 when the result line of a self-test passes.
judge() {
	echo "$1" | awk '
	function near(a, b, pct) { return b > 0 && (a - b) * 100 <= b * pct && (b - a) * 100 <= b * pct }
	/^selftest 1:/ {
		for (i = 3; i <= NF; i++) {
			if ($i == "Hz," && $(i - 2) == "words") tx = $(i - 1)
			else if ($i == "Hz" && $(i - 2) == "words") rx = $(i - 1)
			else if ($i == "gives") want = $(i + 1)
			else if ($i == "txerr") te = $(i + 1)
			else if ($i == "rxerr") re = $(i + 1)
		}
		exit !(near(tx, want, 0.5) && near(rx, want, 0.5) && te == 0 && re == 0)
	}
	/^selftest 2:/ {
		for (i = 1; i <= NF; i++)
			if ($i == "loopback") { m = $(i + 1); n = $(i + 3) }
		exit !(n > 0 && m == n)
	}
	/^selftest 3:/ {
		for (i = 1; i <= NF; i++) {
			if ($i == "frames/s") got = $(i - 1)
			else if ($i == "gives") want = $(i + 1)
			else if ($i == "errors") te = $(i + 1)
		}
		exit !(near(got, want, 10) && te == 0)
	}
	{ exit 1 }'
}

# run N: one self-test of mode N, judged and counted.
run() {
	total=$((total + 1))
	if ! "$sysctlCmd" "$node.selftest=$1" >/dev/null; then
		echo "FAIL selftest $1: sysctl $node.selftest refused"
		return
	fi
	line=$("$sysctlCmd" -n "$node.result") || line=""
	if judge "$line"; then
		passed=$((passed + 1))
		echo "PASS $line"
	else
		echo "FAIL ${line:-no result line}"
	fi
}

"$sysctlCmd" "$node.speed=$rate" >/dev/null || {
	echo "i2s-test: cannot set $node.speed (module loaded and attached?)" >&2
	exit 1
}
i=0
while [ "$i" -lt "$runs" ]; do
	if [ "$mode" = loopback ]; then
		run 2
	else
		run 1
		run 3
	fi
	i=$((i + 1))
done
echo "i2s-test: $passed of $total runs passed"
[ "$passed" -eq "$total" ]
