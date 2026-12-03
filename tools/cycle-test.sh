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
#
# -n count    cycles of "cycles" or "playing" (default 20)
# -a path     bcm2835_audio.ko to load (default bcm2835_audio)
# -u unit     pcm unit (default 0)
# -o output   passed to play-test.sh (jack, hdmi or auto)
# -s seconds  tone length for play-test.sh (default 1)
#
# Environment: KLDLOAD, KLDUNLOAD, KLDSTAT, DEVCTL, SYSCTL, PLAYTEST,
# MELODY, SNDSTAT and SLEEP replace the commands and files used, e.g. by
# stubs in host tests.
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
	echo "usage: cycle-test.sh [-n count] [-a path] [-u unit] [-o output] [-s seconds] refuse|cycles|playing" >&2
	exit 64
}

count=20
audio=bcm2835_audio
unit=0
output=
seconds=1

while getopts n:a:u:o:s: opt; do
	case $opt in
	n) count=$OPTARG ;;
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

case $count in
'' | 0 | *[!0-9]*) usage ;;
esac
case $unit in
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
	else
		echo "FAIL $name"
	fi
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
	i=1
	while [ $i -le "$count" ]; do
		if [ "$mode" = cycles ]; then
			step "cycle $i" cycle
		else
			step "playing $i" playingCycle
		fi
		i=$((i + 1))
	done
	;;
*)
	usage
	;;
esac

echo "$mode: $passed of $total passed"
[ $passed -eq $total ]
