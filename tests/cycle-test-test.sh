#!/bin/sh
# Host tests for tools/cycle-test.sh.  kldload, kldunload, kldstat, devctl,
# sysctl, play-test.sh, melody and sleep are stubs, and /dev/sndstat is a
# file, so no board and no root are needed.  Prints PASS/FAIL per case and
# "N of M passed" at the end; exit status is non-zero if any case failed.
#
#   sh tests/cycle-test-test.sh
#
# The stubs and helpers are in cycle-test-stubs.sh, the cases in
# cycle-test-cases-basic.sh and cycle-test-cases-leak.sh.

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/cycle-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/cycle-test-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

. "$here/cycle-test-stubs.sh"
. "$here/cycle-test-cases-basic.sh"
. "$here/cycle-test-cases-leak.sh"

for c in case_refuse_passes case_refuse_fails_when_vchiq_goes \
    case_cycles_pass case_cycles_initial_load case_cycles_output_unit_seconds \
    case_cycles_second_pcm_fails case_cycles_play_fails \
    case_cycles_no_pcm_waits_10s case_cycles_load_fails \
    case_cycles_unload_fails case_playing_pass case_playing_busy_retried \
    case_playing_refused_fails case_cycles_module_option \
    case_playing_module_and_path case_leak_module_without_vchiq \
    case_leak_clean case_leak_default_pattern_watches_vchi case_leak_default_count \
    case_leak_initial_load_and_warmup_option case_leak_malloc_grows \
    case_leak_zone_grows case_leak_wired_over_threshold \
    case_leak_wired_under_threshold case_leak_threshold_option \
    case_leak_missing_type_in_after case_leak_no_type_matches \
    case_leak_pattern_option case_leak_vmstat_fails \
    case_leak_vmstat_no_wired_line case_leak_vmstat_fails_after \
    case_leak_vchiq_not_loaded case_leak_cycle_fails case_leak_no_tempdir \
    case_leak_default_warmup_unmeasured case_leak_usage_documents_warmup \
    case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
