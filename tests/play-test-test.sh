#!/bin/sh
# Host tests for tools/play-test.sh.  sysctl and melody are replaced by
# stubs through SYSCTL and MELODY, so no board and no root are needed.
# Prints PASS/FAIL per case and "N of M passed" at the end; exit status is
# non-zero if any case failed.
#
#   sh tests/play-test-test.sh
#
# The stubs and helpers are in play-test-stubs.sh, the cases in
# play-test-cases.sh.

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/play-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/play-test-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

. "$here/play-test-stubs.sh"
. "$here/play-test-cases.sh"

for c in case_success case_stream_counters_restart case_underruns_reported_not_fatal case_no_callbacks_growth \
	case_melody_fails case_melody_fails_without_growth case_output_jack \
	case_output_hdmi_auto_unit case_options_passed_to_melody \
	case_dest_set_fails case_counter_missing case_counter_not_numeric \
	case_counter_missing_after case_bad_arguments case_listen_mode \
	case_listen_mode_tone_fails case_listen_mode_tune_fails \
	case_listen_with_output; do
	run_case "$c"
done

echo "$passed of $total passed"
[ "$passed" -eq "$total" ]
