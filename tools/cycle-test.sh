#!/bin/sh
# Load and unload tests for the sound modules on the board.  Every step is
# counted, and each mode ends with "N of M passed".
#
#   cycle-test.sh [options] refuse
#   cycle-test.sh [options] cycles
#   cycle-test.sh [options] playing
#
# refuse   vchiq must stay: "kldunload vchiq" (3 times), "kldunload -f
#          vchiq" (once) and "devctl detach vchiq0" (once) must each fail,
#          and vchiq must still be loaded afterwards.
# cycles   N times: unload bcm2835_audio, load it again, wait for the pcm
#          unit, check that /dev/sndstat lists one pcm device, and play a
#          tone with play-test.sh.
# playing  N times: start a tone, unload bcm2835_audio while it plays, wait
#          for the player to end, load the module again and play a tone.
#          An unload that is refused is retried once the player has ended.
# leak     with vchiq loaded: -w warm-up cycles, a memory snapshot (memsnap.sh:
#          wired pages, matching malloc types and UMA zones), N "cycles", a
#          second snapshot and a before/after/delta table.  Leak when the
#          in-use count of any type or zone grew, or wired pages grew by more
#          than -t.  Wired pages are noisy (other kernel work, page caches),
#          so the default of 64 pages (256 KiB at 4 KiB) leaves room for that;
#          100 cycles leaking one page each still give +100.  The warm-up
#          lets first-use allocations settle before the first snapshot.
#
# -n count    cycles of "cycles", "playing" or "leak" (default 20; 100 for
#             leak unless given)
# -w cycles   warm-up cycles of "leak" before the first snapshot (default 3)
# -t pages    wired pages growth that "leak" tolerates (default 64)
# -p regex    malloc types and zones "leak" watches (default in memsnap.sh)
# -a path     bcm2835_audio.ko to load (default bcm2835_audio)
# -u unit     pcm unit (default 0)
# -o output   passed to play-test.sh (jack, hdmi or auto)
# -s seconds  tone length for play-test.sh (default 1)
#
# Environment: KLDLOAD, KLDUNLOAD, KLDSTAT, DEVCTL, SYSCTL, PLAYTEST,
# MELODY, SNDSTAT, SLEEP and VMSTAT replace the commands and files used,
# e.g. by stubs in host tests.
#
# Exit status: 0 every step passed, 1 a step failed, 64 bad arguments.

set -u

here=$(cd "$(dirname "$0")" && pwd)
kldload=${KLDLOAD:-kldload}
kldunload=${KLDUNLOAD:-kldunload}
kldstat=${KLDSTAT:-kldstat}
devctl=${DEVCTL:-devctl}
sysctl=${SYSCTL:-sysctl}
playtest=${PLAYTEST:-$here/play-test.sh}
melody=${MELODY:-$here/melody}
sndstat=${SNDSTAT:-/dev/sndstat}
sleep=${SLEEP:-sleep}

usage() {
	echo "usage: cycle-test.sh [-n count] [-a path] [-u unit] [-o output] [-s seconds] [-w warmup] [-t pages] [-p regex] refuse|cycles|playing|leak" >&2
	exit 64
}

count=
audio=bcm2835_audio
unit=0
output=
seconds=1
warmup=3
threshold=64
pattern=

while getopts n:a:u:o:s:w:t:p: opt; do
	case $opt in
	n) count=$OPTARG ;;
	w) warmup=$OPTARG ;;
	t) threshold=$OPTARG ;;
	p) pattern=$OPTARG ;;
	a) audio=$OPTARG ;;
	u) unit=$OPTARG ;;
	o) output=$OPTARG ;;
	s) seconds=$OPTARG ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 1 ] || usage
mode=$1

if [ -z "$count" ]; then
	count=20
	[ "$mode" = leak ] && count=100
fi
case $count in
'' | 0 | *[!0-9]*) usage ;;
esac
case $unit in
'' | *[!0-9]*) usage ;;
esac
case $warmup in
'' | *[!0-9]*) usage ;;
esac
case $threshold in
'' | *[!0-9]*) usage ;;
esac
case $output in
'' | jack | hdmi | auto) ;;
*) usage ;;
esac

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
		return 0
	fi
	echo "FAIL $name"
	return 1
}

# fails COMMAND...: succeeds when COMMAND fails.
fails() {
	! "$@" >/dev/null 2>&1
}

loaded() {
	$kldstat -q -n "$1" >/dev/null 2>&1
}

# waitPcm: waits up to 10 s for dev.pcm.<unit> to answer.
waitPcm() {
	tries=0
	while [ $tries -lt 20 ]; do
		$sysctl -n "dev.pcm.$unit.callbacks" >/dev/null 2>&1 && return 0
		$sleep 0.5
		tries=$((tries + 1))
	done
	return 1
}

# onePcm: /dev/sndstat lists exactly one pcm device.
onePcm() {
	[ "$(grep -c '^pcm[0-9]' "$sndstat" 2>/dev/null)" = 1 ]
}

play() {
	if [ -n "$output" ]; then
		sh "$playtest" -u "$unit" -o "$output" -s "$seconds"
	else
		sh "$playtest" -u "$unit" -s "$seconds"
	fi
}

# reload: loads the audio module, waits for its pcm unit and plays.
reload() {
	$kldload "$audio" && waitPcm && onePcm && play
}

# cycle: one unload and load with a tone at the end.
cycle() {
	$kldunload bcm2835_audio && ! loaded bcm2835_audio && reload
}

# playingCycle: unloads while a tone plays, then loads and plays again.
playingCycle() {
	$melody -d /dev/dsp tone 440 10 >/dev/null 2>&1 &
	player=$!
	$sleep 2
	if $kldunload bcm2835_audio; then
		echo "unload during playback: done"
	else
		echo "unload during playback: refused, retried after the player"
		wait $player
		$kldunload bcm2835_audio || return 1
	fi
	wait $player
	echo "player exit status $?"
	! loaded bcm2835_audio && reload
}

# runCycles NAME COMMAND N: N steps "NAME i" running COMMAND; cyclesOk
# counts the ones that passed.
runCycles() {
	cyclesOk=0
	i=1
	while [ $i -le "$3" ]; do
		step "$1 $i" "$2" && cyclesOk=$((cyclesOk + 1))
		i=$((i + 1))
	done
}

# leakRun: warm-up, snapshot, "count" cycles, snapshot, verdict (a step).
leakRun() {
	. "$here/memsnap.sh"
	snapDir=$(mktemp -d "${TMPDIR:-/tmp}/cycle-test.XXXXXX") || exit 1
	trap 'rm -rf "$snapDir"' EXIT HUP INT TERM
	step "vchiq loaded" loaded vchiq || return 1
	loaded bcm2835_audio || step "initial load" reload
	runCycles warm-up cycle "$warmup"
	step "snapshot before" memSnapshot "$snapDir/before" "$pattern" || return 1
	runCycles cycle cycle "$count"
	step "snapshot after" memSnapshot "$snapDir/after" "$pattern" || return 1
	step "leak verdict" memCompare "$snapDir/before" "$snapDir/after" \
	    "$threshold" "$cyclesOk" "$count"
}

case $mode in
refuse)
	for i in 1 2 3; do
		step "kldunload vchiq ($i)" fails $kldunload vchiq
	done
	step "kldunload -f vchiq" fails $kldunload -f vchiq
	step "devctl detach vchiq0" fails $devctl detach vchiq0
	step "vchiq still loaded" loaded vchiq
	;;
cycles | playing)
	if ! loaded bcm2835_audio; then
		step "initial load" reload
	fi
	if [ "$mode" = cycles ]; then
		runCycles cycle cycle "$count"
	else
		runCycles playing playingCycle "$count"
	fi
	;;
leak)
	leakRun
	;;
*)
	usage
	;;
esac

echo "$mode: $passed of $total passed"
[ $passed -eq $total ]
