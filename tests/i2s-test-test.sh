#!/bin/sh
# Host tests for tools/i2s-test.sh.  sysctl is replaced by a stub through
# SYSCTL: writes are logged, "-n ...result" prints the next line of
# $STUB_DIR/results.  No board and no root are needed.  Prints PASS/FAIL
# per case and "N of M passed"; exit status non-zero if a case failed.
#
#   sh tests/i2s-test-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/i2s-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/i2s-test-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

cat > "$work/sysctl" <<'STUB'
#!/bin/sh
w=$STUB_DIR
if [ "$1" = "-n" ]; then
	n=$(cat "$w/next")
	echo $((n + 1)) > "$w/next"
	line=$(sed -n "$((n + 1))p" "$w/results")
	[ -n "$line" ] || exit 1
	echo "$line"
	exit 0
fi
echo "$1" >> "$w/sets"
case $1 in *.speed=*) [ -f "$w/nospeed" ] && exit 1 ;; esac
case $1 in *.selftest=*) [ -f "$w/refuse" ] && exit 1 ;; esac
exit 0
STUB
chmod +x "$work/sysctl"

ok1='selftest 1: sync before no after yes, fifo 32 words, tx 4800 words 47996 Hz, rx 4800 words 47992 Hz (clock gives 47999 Hz), rx nonzero 0 of 4800, txerr 0 rxerr 0'
ok3='selftest 3: dma channel 5, 24 blocks in 507 ms, 48469 frames/s (clock gives 47999 Hz), tx errors 0'
ok2='selftest 2: loopback 4800 of 4800 words equal, first pattern word 31, txerr 0 rxerr 0'

# setup LINES...: fresh stub state whose result lines are LINES in order.
setup() {
	rm -rf "$work/s"
	mkdir -p "$work/s"
	STUB_DIR=$work/s
	export STUB_DIR
	echo 0 > "$STUB_DIR/next"
	: > "$STUB_DIR/results"
	: > "$STUB_DIR/sets"
	for l in "$@"; do
		echo "$l" >> "$STUB_DIR/results"
	done
}

# record NAME OK: count one case.
record() {
	total=$((total + 1))
	if [ "$2" -eq 0 ]; then
		passed=$((passed + 1))
		echo "PASS $1"
	else
		echo "FAIL $1"
	fi
}

# expect NAME WANTRC PATTERN ARGS...: run the script, check rc and output.
expect() {
	name=$1
	want=$2
	pattern=$3
	shift 3
	out=$(SYSCTL=$work/sysctl sh "$script" "$@" 2>&1)
	rc=$?
	[ "$rc" -eq "$want" ] && echo "$out" | grep -q -- "$pattern"
	ok=$?
	record "$name" "$ok"
	[ "$ok" -eq 0 ] || echo "$out" | sed 's/^/    /'
}

setup "$ok1" "$ok3" "$ok1" "$ok3"
expect "two rounds of selftest 1 and 3 pass" 0 "4 of 4 runs passed" -n 2 selftest
grep -q '^dev.bcm2835_i2s.0.speed=48000$' "$STUB_DIR/sets"
record "default unit 0 and rate 48000 are set" $?

setup "$ok1" "$ok3"
expect "unit and rate are passed" 0 "2 of 2 runs passed" -u 1 -r 44100 -n 1 selftest
grep -q '^dev.bcm2835_i2s.1.speed=44100$' "$STUB_DIR/sets" &&
    grep -q '^dev.bcm2835_i2s.1.selftest=3$' "$STUB_DIR/sets"
record "sysctl names carry the unit" $?

setup "$(echo "$ok1" | sed 's/47992 Hz/47700 Hz/')" "$ok3"
expect "RX rate 0.6 % off fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$(echo "$ok1" | sed 's/tx 4800 words 47996/tx 4800 words 48300/')" "$ok3"
expect "TX rate 0.6 % off fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$(echo "$ok1" | sed 's/txerr 0/txerr 1/')" "$ok3"
expect "a TX FIFO error fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$(echo "$ok1" | sed 's/rxerr 0/rxerr 1/')" "$ok3"
expect "an RX FIFO error fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$ok1" "$(echo "$ok3" | sed 's/tx errors 0/tx errors 2/')"
expect "DMA TX errors fail" 1 "1 of 2 runs passed" -n 1 selftest

setup "$ok1" "$(echo "$ok3" | sed 's/tx errors 0/tx errors 1 (first after block 7)/')"
expect "a DMA TX error with its block fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$ok1" "$(echo "$ok3" | sed 's/48469 frames/60000 frames/')"
expect "DMA rate 25 % off fails" 1 "1 of 2 runs passed" -n 1 selftest

setup "$ok2" "$ok2" "$ok2"
expect "three loop-backs pass" 0 "3 of 3 runs passed" -n 3 loopback

setup "selftest 2: loopback 0 of 0 words equal, first pattern word -1, txerr 0 rxerr 0"
expect "no word received (no jumper) fails" 1 "0 of 1 runs passed" -n 1 loopback

setup "selftest 2: loopback 4799 of 4800 words equal, first pattern word 31, txerr 0 rxerr 0"
expect "one wrong word fails" 1 "0 of 1 runs passed" -n 1 loopback

setup
expect "no result line fails" 1 "FAIL no result line" -n 1 loopback

setup "clock probe 0x098: ctl 00000200 div 00000000, busy yes, sync before no, sync after yes"
expect "a line of another kind fails" 1 "0 of 1 runs passed" -n 1 loopback

setup "$ok2"
touch "$STUB_DIR/refuse"
expect "a refused selftest write fails" 1 "selftest 2: sysctl dev.bcm2835_i2s.0.selftest refused" -n 1 loopback

setup
touch "$STUB_DIR/nospeed"
expect "module not attached" 1 "cannot set dev.bcm2835_i2s.0.speed" selftest

setup
expect "no mode" 2 "usage" -n 1
expect "unknown mode" 2 "usage" play
expect "unknown option" 2 "usage" -x selftest
expect "runs not a number" 2 "usage" -n x selftest
expect "two modes" 2 "usage" selftest loopback

echo "$passed of $total passed"
[ "$passed" -eq "$total" ]
