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
# cycles   N times: unload the sound module (-m), load it again, wait for
#          the pcm unit, check that /dev/sndstat lists one pcm device, and
#          play a tone with play-test.sh.
# playing  N times: start a tone, unload the sound module while it plays,
#          wait for the player to end, load the module again and play a
#          tone.  An unload that is refused is retried once the player has
#          ended.
# leak     with vchiq loaded (only checked for bcm2835_audio, the one module
#          that needs it): -w warm-up cycles, a memory snapshot (memsnap.sh:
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
# -w cycles   warm-up cycles of "leak" before the first snapshot (default 5);
#             first-use allocations of a cold board settle there [M]
# -t pages    wired pages growth that "leak" tolerates (default 64)
# -p regex    malloc types and zones "leak" watches (default in memsnap.sh)
# -m module   sound module the cycles unload and load (default
#             bcm2835_audio), e.g. bcm2835_pwmaudio
# -a path     module file to load (default: the -m name)
# -u unit     pcm unit (default 0)
# -o output   passed to play-test.sh (jack, hdmi or auto)
# -s seconds  tone length for play-test.sh (default 1)
#
# Environment: KLDLOAD, KLDUNLOAD, KLDSTAT, DEVCTL, SYSCTL, PLAYTEST,
# MELODY, SNDSTAT, SLEEP and VMSTAT replace the commands and files used,
# e.g. by stubs in host tests.
#
# Exit status: 0 every step passed, 1 a step failed, 64 bad arguments.
#
# The steps and cycles are in cycle-test-lib.sh (same directory); memory
# snapshots come from memsnap.sh.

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
	echo "usage: cycle-test.sh [-n count] [-m module] [-a path] [-u unit] [-o output] [-s seconds] [-w warmup] [-t pages] [-p regex] refuse|cycles|playing|leak" >&2
	exit 64
}

count=
module=bcm2835_audio
audio=
unit=0
output=
seconds=1
warmup=5
threshold=64
pattern=

while getopts n:m:a:u:o:s:w:t:p: opt; do
	case $opt in
	n) count=$OPTARG ;;
	w) warmup=$OPTARG ;;
	t) threshold=$OPTARG ;;
	p) pattern=$OPTARG ;;
	m) module=$OPTARG ;;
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
case $module in
'' | *[!a-z0-9_]*) usage ;;
esac
[ -n "$audio" ] || audio=$module

. "$here/cycle-test-lib.sh"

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
	if ! loaded "$module"; then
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
