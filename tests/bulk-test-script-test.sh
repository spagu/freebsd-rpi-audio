#!/bin/sh
# Host tests for tools/bulk-test.sh (with tools/memsnap.sh).  The client,
# vmstat, sysctl and sleep
# are stubs, so no board and no /dev/vchiq are needed.  The stub client
# switches the stub counters from "before" to "after" when it runs.  Prints
# PASS/FAIL per case and "N of M passed" at the end; exit status is
# non-zero if any case failed.
#
#   sh tests/bulk-test-script-test.sh
#
# The stubs and helpers are in bulk-test-script-stubs.sh, the cases in
# bulk-test-script-cases.sh and bulk-test-script-cases-warmup.sh.

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/bulk-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/bulk-test-script-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

. "$here/bulk-test-script-stubs.sh"
. "$here/bulk-test-script-cases.sh"
. "$here/bulk-test-script-cases-warmup.sh"
. "$here/bulk-test-script-cases-zone.sh"

for c in case_run_passes case_prints_table_of_matched_types \
    case_bounce_delta case_no_bounce_zone case_options_reach_client case_aligned_offset_reaches_client \
    case_client_failure case_wired_leak_fails case_wired_allowance \
    case_wired_shrink_passes case_malloc_leak_fails \
    case_zone_leak_fails case_missing_wired_line_fails case_abort_mode \
    case_abort_leak_fails case_probe_mode case_probe_failure \
    case_missing_client case_bad_arguments \
    case_warmup_before_snapshot case_warmup_hides_pool_growth \
    case_warmup_disabled case_warmup_count case_warmup_abort \
    case_warmup_probe_none case_warmup_failure_not_counted \
    case_pool_line case_pool_line_absent case_warmup_bad_count \
    case_tunable_selects_zone case_tunable_pool_line case_tunable_zone_absent \
    case_tunable_default_value case_tunable_unreadable; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
