#!/bin/sh
# Plays a tone with melody on the board and checks that the sound driver
# did work: dev.pcm.<unit> counters are read before and after, and the run
# fails when melody fails or the callbacks counter did not grow.  callbacks
# and underruns count for the life of the driver and are printed as growth;
# submitted and retrieved belong to the last stream (bcm2835_audio sets them
# to 0 when a stream starts) and are printed as they are after the tone.
#
#   play-test.sh [-u unit] [-o jack|hdmi|auto] [-d device] [-s seconds]
#   play-test.sh [-u unit] [-o jack|hdmi|auto] [-d device] -l
#
# -u unit     pcm unit (default 0)
# -o output   sets dev.pcm.<unit>.dest (auto 0, jack 1, hdmi 2); nothing
#             else is set, and without -o nothing is set at all
# -d device   OSS device given to melody (default /dev/dsp)
# -s seconds  length of the tone (default 3)
# -l          listening mode for the owner: plays the tone, then the tune,
#             and prints what should be heard; counters are not checked
#
# Environment: SYSCTL (default sysctl) and MELODY (default melody next to
# this script, or ./melody) can be replaced, e.g. by stubs in host tests.
#
# Exit status: 0 ok, 1 melody failed, 2 callbacks did not grow,
# 64 bad arguments, 69 counters could not be read.

set -u

here=$(cd "$(dirname "$0")" && pwd)
sysctl=${SYSCTL:-sysctl}
melody=${MELODY:-$here/melody}

usage() {
	echo "usage: play-test.sh [-u unit] [-o jack|hdmi|auto] [-d device] [-s seconds | -l]" >&2
	exit 64
}

unit=0
output=
device=/dev/dsp
seconds=3
listen=0

while getopts u:o:d:s:l opt; do
	case $opt in
	u) unit=$OPTARG ;;
	o) output=$OPTARG ;;
	d) device=$OPTARG ;;
	s) seconds=$OPTARG ;;
	l) listen=1 ;;
	*) usage ;;
	esac
done
shift $((OPTIND - 1))
[ $# -eq 0 ] || usage

case $unit in
'' | *[!0-9]*) usage ;;
esac
case $seconds in
'' | *[!0-9.]*) usage ;;
esac
case $output in
'') dest= ;;
auto) dest=0 ;;
jack) dest=1 ;;
hdmi) dest=2 ;;
*) usage ;;
esac

# counter NAME: prints the value of dev.pcm.<unit>.NAME, or fails.
counter() {
	value=$($sysctl -n "dev.pcm.$unit.$1" 2>/dev/null) || return 1
	case $value in
	'' | *[!0-9]*) return 1 ;;
	esac
	echo "$value"
}

# readCounters PREFIX: sets PREFIXcallbacks, PREFIXunderruns, ...
readCounters() {
	for name in callbacks underruns submitted retrieved; do
		value=$(counter "$name") || {
			echo "play-test: cannot read dev.pcm.$unit.$name" >&2
			exit 69
		}
		eval "$1$name=\$value"
	done
}

if [ -n "$dest" ]; then
	$sysctl "dev.pcm.$unit.dest=$dest" >/dev/null || {
		echo "play-test: cannot set dev.pcm.$unit.dest" >&2
		exit 69
	}
fi

if [ $listen -eq 1 ]; then
	echo "You should hear: a steady 440 Hz tone for $seconds seconds (like a tuning fork)."
	"$melody" -d "$device" tone 440 "$seconds" || exit 1
	echo "You should hear: a short rising and falling tune of about 17 notes, ending on a low long note."
	"$melody" -d "$device" tune || exit 1
	echo "play-test: listening run finished"
	exit 0
fi

readCounters before_
"$melody" -d "$device" tone 440 "$seconds"
rc=$?
readCounters after_

callbacks=$((after_callbacks - before_callbacks))
underruns=$((after_underruns - before_underruns))
echo "callbacks +$callbacks, underruns +$underruns, last stream: submitted $after_submitted, retrieved $after_retrieved"

if [ $rc -ne 0 ]; then
	echo "play-test: FAIL melody exited with status $rc" >&2
	exit 1
fi
if [ $callbacks -le 0 ]; then
	echo "play-test: FAIL callbacks did not grow" >&2
	exit 2
fi
echo "play-test: PASS"
