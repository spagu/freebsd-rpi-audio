# Cases of tests/bulk-test-script-test.sh.  Source it after bulk-test-script-stubs.sh.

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

case_aligned_offset_reaches_client() {
	setup
	run -p aligned -o 64 run
	[ $rc -eq 0 ] &&
		grep -q "^-m run -p aligned -r 1 -o 64 -s echo -t 10 *$" "$STUB_DIR/client.args"
	setup
	run -o 0 run
	grep -q "^-m run -p quick -r 1 -o 0 -s echo -t 10 *$" "$STUB_DIR/client.args"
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
	    "-s abcde run" "-z run" "-o x run" "-o 4096 run" "-o -1 run" \
	    "-o 3 -p aligned run" "-p aligned -o 3 run"; do
		# shellcheck disable=SC2086
		run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:" "$work/out" || return 1
	done
}
