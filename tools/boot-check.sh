#!/bin/sh
# Checks on the board, after a boot, that the sound modules came up by
# themselves.  It only reads: nothing is loaded, unloaded or written, and
# rc.conf and loader.conf are not touched.  Every check is counted and the
# run ends with "N of M passed".
#
#   boot-check.sh [-u unit] [-p] [-s seconds]
#
# Checks:
#   vchiq loaded            kldstat -n: the file vchiq.ko is loaded
#   bcm2835_audio loaded    kldstat -n: the file bcm2835_audio.ko is loaded
#   sound loaded            kldstat -m: the module sound is present
#                           (built into GENERIC, so it is not a file)
#   vchiq0 attached         dev.vchiq.0.%driver is vchiq
#   /dev/vchiq              the device node exists
#   pcm in sndstat          /dev/sndstat lists at least one pcm device
#   dmesg order             vchiq0 is attached before pcm<unit> in dmesg
#   tone (only with -p)     play-test.sh plays a tone and the counters grow
#
# It also prints the kld_list line to give to sysrc(8) when the modules are
# not in kld_list yet; the owner runs it, this script does not.
#
# To test a start at boot, run it right after a boot and before anything
# is loaded by hand: the script cannot tell a module loaded at boot from
# one loaded later, only dmesg order and the kld_list line hint at it.
#
# -u unit     pcm unit to look for in dmesg and to play on (default 0)
# -p          play a tone with play-test.sh
# -s seconds  length of the tone (default 1)
#
# Environment: KLDSTAT, SYSCTL, DMESG, SYSRC, PLAYTEST, SNDSTAT and
# VCHIQDEV replace the commands and files used, e.g. by stubs in host tests.
#
# Exit status: 0 every check passed, 1 a check failed, 64 bad arguments.

set -u

here=$(cd "$(dirname "$0")" && pwd)
kldstat=${KLDSTAT:-kldstat}
sysctl=${SYSCTL:-sysctl}
dmesg=${DMESG:-dmesg}
sysrc=${SYSRC:-sysrc}
playtest=${PLAYTEST:-$here/play-test.sh}
sndstat=${SNDSTAT:-/dev/sndstat}
vchiqdev=${VCHIQDEV:-/dev/vchiq}

usage() {
	echo "usage: boot-check.sh [-u unit] [-p] [-s seconds]" >&2
	exit 64
}

unit=0
play=0
seconds=1

while getopts u:ps: opt; do
	case $opt in
	u) unit=$OPTARG ;;
	p) play=1 ;;
	s) seconds=$OPTARG ;;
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

# loadedFile NAME: the file NAME.ko is loaded.  The driver modules are
# listed by kldstat -m as simplebus/vchiq and vchiq/bcm2835_audio, so they
# are found by file name.
loadedFile() {
	$kldstat -q -n "$1" >/dev/null 2>&1
}

# loadedModule NAME: the module NAME is present, in the kernel or as a file.
loadedModule() {
	$kldstat -q -m "$1" >/dev/null 2>&1
}

vchiqAttached() {
	[ "$($sysctl -n 'dev.vchiq.0.%driver' 2>/dev/null)" = vchiq ]
}

hasDevice() {
	[ -e "$vchiqdev" ]
}

hasPcm() {
	[ "$(grep -c '^pcm[0-9]' "$sndstat" 2>/dev/null)" -ge 1 ]
}

# firstLine PREFIX: number of the first dmesg line that starts with PREFIX,
# empty when there is none (the dmesg buffer may have wrapped).
firstLine() {
	$dmesg 2>/dev/null | grep -n "^$1" | head -n 1 | cut -d: -f1
}

# orderInDmesg: both attach lines are in dmesg, vchiq0 first.  Prints them.
orderInDmesg() {
	vchiqLine=$(firstLine "vchiq0:")
	pcmLine=$(firstLine "pcm$unit:")
	echo "dmesg line of vchiq0: ${vchiqLine:-none}, of pcm$unit: ${pcmLine:-none}"
	[ -n "$vchiqLine" ] && [ -n "$pcmLine" ] && [ "$vchiqLine" -lt "$pcmLine" ]
}

# inKldList NAME: NAME is a word of the current kld_list.
inKldList() {
	case " $current " in
	*" $1 "*) return 0 ;;
	esac
	return 1
}

tone() {
	sh "$playtest" -u "$unit" -s "$seconds"
}

step "vchiq loaded" loadedFile vchiq
step "bcm2835_audio loaded" loadedFile bcm2835_audio
step "sound loaded" loadedModule sound
step "vchiq0 attached" vchiqAttached
step "$vchiqdev exists" hasDevice
step "pcm in sndstat" hasPcm
step "dmesg order" orderInDmesg
if [ $play -eq 1 ]; then
	step "tone" tone
fi

echo "boot-check: $passed of $total passed"

# What the owner would run to start the modules at boot.  Read only:
# sysrc -n prints the current kld_list.
current=$($sysrc -n kld_list 2>/dev/null)
if inKldList vchiq && inKldList bcm2835_audio; then
	echo "kld_list already holds vchiq and bcm2835_audio: $current"
else
	echo "to start at boot, run as root: sysrc kld_list+=\"vchiq bcm2835_audio\""
fi

[ $passed -eq $total ]
