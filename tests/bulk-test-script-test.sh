#!/bin/sh
# Host tests for tools/bulk-test.sh (with tools/memsnap.sh).  The client,
# vmstat, sysctl and sleep
# are stubs, so no board and no /dev/vchiq are needed.  The stub client
# switches the stub counters from "before" to "after" when it runs.  Prints
# PASS/FAIL per case and "N of M passed" at the end; exit status is
# non-zero if any case failed.
#
#   sh tests/bulk-test-script-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/bulk-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/bulk-test-script-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

cat > "$work/client" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/client.args"
echo after > "$STUB_DIR/phase"
exit "$(cat "$STUB_DIR/client.rc")"
EOF
cat > "$work/vmstat" <<'EOF'
#!/bin/sh
phase=$(cat "$STUB_DIR/phase")
cat "$STUB_DIR/vmstat$1.$phase" 2>/dev/null
exit 0
EOF
cat > "$work/sysctl" <<'EOF'
#!/bin/sh
phase=$(cat "$STUB_DIR/phase")
if [ "$1" = "-n" ]; then
	echo "$(cat "$STUB_DIR/bounced.$phase")"
elif [ -f "$STUB_DIR/nozone" ]; then
	echo "hw.busdma.zone0.lowaddr: 0xffffffff"
else
	echo "hw.busdma.zone0.lowaddr: 0xffffffff"
	echo "hw.busdma.zone1.lowaddr: 0x3fffffff"
fi
EOF
cat > "$work/sleep" <<'EOF'
#!/bin/sh
echo "$1" >> "$STUB_DIR/sleeps"
EOF
chmod +x "$work/client" "$work/vmstat" "$work/sysctl" "$work/sleep"

# Fresh state: the counters are the same before and after.
setup() {
	rm -rf "$work/state"
	mkdir -p "$work/state"
	STUB_DIR=$work/state
	export STUB_DIR
	echo before > "$STUB_DIR/phase"
	echo 0 > "$STUB_DIR/client.rc"
	for ph in before after; do
		printf '   1000 pages wired down\n    500 pages free\n' > "$STUB_DIR/vmstat-s.$ph"
		printf 'vcpagelist 0 0K 12 64\nVCHI 7 3K 107 64\nfoo 1 1K 1 1\n' > "$STUB_DIR/vmstat-m.$ph"
		printf 'vchiq_zone:  64, 0, 2, 5, 100, 0, 0\n' > "$STUB_DIR/vmstat-z.$ph"
		echo 10 > "$STUB_DIR/bounced.$ph"
	done
}

# run ARGS...: output in $work/out, status in $rc.
run() {
	BULKTEST=$work/client VMSTAT=$work/vmstat SYSCTL=$work/sysctl \
	    SLEEP=$work/sleep sh "$script" "$@" >"$work/out" 2>&1
	rc=$?
}

run_case() {
	total=$((total + 1))
	if "$1"; then
		passed=$((passed + 1))
		echo "PASS $1"
	else
		echo "FAIL $1"
	fi
}

case_run_passes() {
	setup
	run run
	[ $rc -eq 0 ] &&
		grep -q "^run: 4 of 4 passed$" "$work/out" &&
		grep -q "^PASS client run$" "$work/out" &&
		grep -q "^PASS leak verdict: 1 of 1 cycles, no type or zone grew, wired +0 pages (limit 64)$" "$work/out" &&
		grep -q "^PASS memory returned$" "$work/out" &&
		grep -q "^-m run -p quick -r 1 -s echo -t 10 *$" "$STUB_DIR/client.args"
}

case_prints_table_of_matched_types() {
	setup
	run run
	grep -q "^malloc *vcpagelist *0 *0 *+0" "$work/out" &&
		grep -q "^malloc *VCHI *7 *7 *+0" "$work/out" &&
		grep -q "^zone *vchiq_zone *2 *2 *+0" "$work/out" &&
		! grep -q "^malloc *foo" "$work/out" &&
		grep -q "^bounce pages used in the 1 GiB zone: 0$" "$work/out"
}

case_bounce_delta() {
	setup
	echo 70 > "$STUB_DIR/bounced.after"
	run run
	grep -q "^bounce pages used in the 1 GiB zone: 60$" "$work/out"
}

case_no_bounce_zone() {
	setup
	touch "$STUB_DIR/nozone"
	run run
	[ $rc -eq 0 ] &&
		grep -q "^bounce pages used in the 1 GiB zone: 0$" "$work/out"
}

case_options_reach_client() {
	setup
	run -p full -r 3 -s func -t 4 -x run
	grep -q "^-m run -p full -r 3 -s func -t 4 -x$" "$STUB_DIR/client.args"
}

case_client_failure() {
	setup
	echo 1 > "$STUB_DIR/client.rc"
	run run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL client run$" "$work/out" &&
		grep -q "^run: 3 of 4 passed$" "$work/out"
}

case_wired_leak_fails() {
	setup
	printf '   1300 pages wired down\n    200 pages free\n' > "$STUB_DIR/vmstat-s.after"
	run run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL leak verdict: 1 of 1 cycles, wired +300 pages (limit 64)$" "$work/out" &&
		grep -q "^FAIL memory returned$" "$work/out"
}

case_wired_allowance() {
	setup
	printf '   1300 pages wired down\n    200 pages free\n' > "$STUB_DIR/vmstat-s.after"
	run -w 300 run
	[ $rc -eq 0 ] && grep -q "^PASS leak verdict: .*wired +300 pages (limit 300)$" "$work/out"
}

case_wired_shrink_passes() {
	setup
	printf '    900 pages wired down\n    600 pages free\n' > "$STUB_DIR/vmstat-s.after"
	run run
	[ $rc -eq 0 ]
}

case_malloc_leak_fails() {
	setup
	printf 'vcpagelist 3 1K 15 64\nVCHI 7 3K 107 64\n' > "$STUB_DIR/vmstat-m.after"
	run -r 3 run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL leak verdict: 3 of 3 cycles, malloc vcpagelist +3 in use (1.00 per cycle), " "$work/out"
}

case_zone_leak_fails() {
	setup
	printf 'vchiq_zone:  64, 0, 9, 0, 107, 0, 0\n' > "$STUB_DIR/vmstat-z.after"
	run run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL leak verdict: .*zone vchiq_zone +7 in use" "$work/out"
}

case_missing_wired_line_fails() {
	setup
	for ph in before after; do : > "$STUB_DIR/vmstat-s.$ph"; done
	run run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL memory snapshot before$" "$work/out" &&
		grep -q "^FAIL memory snapshot after$" "$work/out"
}

case_abort_mode() {
	setup
	run -a 2 abort
	[ $rc -eq 0 ] &&
		grep -q "^abort: 4 of 4 passed$" "$work/out" &&
		grep -q "^PASS leak verdict: 2 of 2 cycles" "$work/out" &&
		grep -q "^-m abort -a 2 -s echo -t 10 *$" "$STUB_DIR/client.args"
}

case_abort_leak_fails() {
	setup
	printf '   1100 pages wired down\n    400 pages free\n' > "$STUB_DIR/vmstat-s.after"
	run -w 10 abort
	[ $rc -eq 1 ] && grep -q "^FAIL leak verdict: 5 of 5 cycles, wired +100 pages (limit 10)$" "$work/out"
}

case_probe_mode() {
	setup
	run -s func probe
	[ $rc -eq 0 ] &&
		grep -q "^probe: 3 of 3 passed$" "$work/out" &&
		grep -q "^-m probe -s func -t 10 *$" "$STUB_DIR/client.args" &&
		! grep -q "memory returned" "$work/out"
}

case_probe_failure() {
	setup
	echo 1 > "$STUB_DIR/client.rc"
	run probe
	[ $rc -eq 1 ] && grep -q "^probe: 2 of 3 passed$" "$work/out"
}

case_missing_client() {
	setup
	BULKTEST=$work/nothing VMSTAT=$work/vmstat SYSCTL=$work/sysctl \
	    SLEEP=$work/sleep sh "$script" run >"$work/out" 2>&1
	rc=$?
	[ $rc -eq 69 ] && grep -q "is missing" "$work/out"
}

case_bad_arguments() {
	setup
	for args in "" "bogus" "run extra" "-p slow run" "-r 0 run" "-r x run" \
	    "-a 0 abort" "-t 0 run" "-w x run" "-w -1 run" "-s ab run" \
	    "-s abcde run" "-z run"; do
		# shellcheck disable=SC2086
		run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:" "$work/out" || return 1
	done
}

for c in case_run_passes case_prints_table_of_matched_types \
    case_bounce_delta case_no_bounce_zone case_options_reach_client \
    case_client_failure case_wired_leak_fails case_wired_allowance \
    case_wired_shrink_passes case_malloc_leak_fails \
    case_zone_leak_fails case_missing_wired_line_fails case_abort_mode \
    case_abort_leak_fails case_probe_mode case_probe_failure \
    case_missing_client case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
