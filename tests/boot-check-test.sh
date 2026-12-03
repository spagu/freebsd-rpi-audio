#!/bin/sh
# Host tests for tools/boot-check.sh.  kldstat, sysctl, dmesg, sysrc and
# play-test.sh are stubs, and /dev/sndstat and /dev/vchiq are plain files,
# so no board and no root are needed.  Prints PASS/FAIL per case and
# "N of M passed" at the end; exit status is non-zero if any case failed.
#
#   sh tests/boot-check-test.sh
#
# The stubs and helpers are in boot-check-stubs.sh, the cases in
# boot-check-cases.sh.

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/boot-check.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/boot-check-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

. "$here/boot-check-stubs.sh"
. "$here/boot-check-cases.sh"

for c in case_all_pass case_prints_sysrc_line case_kld_list_already_set \
    case_kld_list_half_set case_vchiq_not_loaded case_audio_not_loaded \
    case_sound_not_loaded case_vchiq_not_attached case_sysctl_fails \
    case_no_device_node case_no_pcm case_sndstat_missing case_two_pcm_pass \
    case_order_wrong case_order_no_vchiq_line case_order_no_pcm_line \
    case_unit_option case_tone_passes case_tone_fails \
    case_everything_fails case_reads_only case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
