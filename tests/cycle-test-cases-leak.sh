# Cases of tests/cycle-test-test.sh for the leak mode.  Source it after
# cycle-test-stubs.sh.

case_leak_clean() {
	setup
	run -n 3 leak
	[ $rc -eq 0 ] &&
		grep -q "^PASS leak verdict: 3 of 3 cycles, no type or zone grew, wired +0 pages (limit 64)$" "$work/out" &&
		grep -q "^leak: 12 of 12 passed$" "$work/out" &&
		grep -q "^PASS warm-up 5$" "$work/out" &&
		! grep -q "initial load" "$work/out" &&
		[ "$(lines "$STUB_DIR/loads")" = 8 ] &&
		grep -q "^malloc  *vchiq  *10  *10  *+0  *+0$" "$work/out" &&
		grep -q "^malloc  *pcm_buf  *5  *5 " "$work/out" &&
		grep -q "^zone  *busdma_bounce  *2  *2 " "$work/out" &&
		! grep -q "devbuf\|UMA_Kegs\|bogus" "$work/out"
}

# The malloc type of the driver is "VCHI" on 15.1; the default pattern of
# memsnap.sh must watch it (and vcpagelist), not only names with "vchiq".
case_leak_default_pattern_watches_vchi() {
	setup
	run -n 1 leak
	[ $rc -eq 0 ] &&
		grep -q "^malloc  *VCHI  *7  *7 " "$work/out" &&
		grep -q "^malloc  *vcpagelist  *0  *0 " "$work/out"
}

case_leak_default_count() {
	setup
	run leak
	[ $rc -eq 0 ] &&
		grep -q "^leak: 109 of 109 passed$" "$work/out" &&
		grep -q "100 of 100 cycles" "$work/out"
}

case_leak_initial_load_and_warmup_option() {
	setup
	rm "$STUB_DIR/loaded.bcm2835_audio"
	run -n 2 -w 1 leak
	[ $rc -eq 0 ] &&
		grep -q "^PASS initial load$" "$work/out" &&
		grep -q "^PASS warm-up 1$" "$work/out" &&
		! grep -q "warm-up 2" "$work/out" &&
		[ "$(lines "$STUB_DIR/loads")" = 4 ]
}

case_leak_malloc_grows() {
	setup
	touch "$STUB_DIR/grow.m"
	run -n 4 -w 0 leak
	[ $rc -eq 1 ] &&
		grep -q "^malloc  *pcm_buf  *5  *9  *+4 " "$work/out" &&
		grep -q "^FAIL leak verdict: 4 of 4 cycles, malloc pcm_buf +4 in use (1.00 per cycle), wired +0 pages" "$work/out" &&
		grep -q "^leak: 7 of 8 passed$" "$work/out"
}

case_leak_zone_grows() {
	setup
	touch "$STUB_DIR/grow.z"
	run -n 2 leak
	[ $rc -eq 1 ] &&
		grep -q "zone busdma_bounce +2 in use (1.00 per cycle)" "$work/out" &&
		! grep -q "malloc .* in use" "$work/out"
}

case_leak_wired_over_threshold() {
	setup
	echo 30 > "$STUB_DIR/grow.w"
	run -n 3 leak
	[ $rc -eq 1 ] &&
		grep -q "^wired  *pages  *10150  *10240  *+90 " "$work/out" &&
		grep -q "^FAIL leak verdict: 3 of 3 cycles, wired +90 pages (limit 64)$" "$work/out"
}

case_leak_wired_under_threshold() {
	setup
	echo 10 > "$STUB_DIR/grow.w"
	run -n 3 leak
	[ $rc -eq 0 ] && grep -q "wired +30 pages (limit 64)" "$work/out"
}

case_leak_threshold_option() {
	setup
	echo 10 > "$STUB_DIR/grow.w"
	run -n 3 -t 29 leak
	[ $rc -eq 1 ] || return 1
	grep -q "^FAIL leak verdict: 3 of 3 cycles, wired +30 pages (limit 29)$" "$work/out" || return 1
	setup
	echo 10 > "$STUB_DIR/grow.w"
	run -n 3 -t 30 leak
	[ $rc -eq 0 ]
}

case_leak_missing_type_in_after() {
	setup
	touch "$STUB_DIR/drop.m"
	run -n 2 -w 0 leak
	[ $rc -eq 0 ] &&
		grep -q "^malloc  *vchiq  *10  *0  *-10 .* gone$" "$work/out" &&
		grep -q "^PASS leak verdict" "$work/out"
}

case_leak_no_type_matches() {
	setup
	run -n 2 -p 'no_such_type' leak
	[ $rc -eq 0 ] &&
		grep -q "^note: no malloc type or zone matched" "$work/out" &&
		grep -q "^PASS leak verdict: 2 of 2 cycles" "$work/out"
}

case_leak_pattern_option() {
	setup
	run -n 1 -p '^devbuf$' leak
	[ $rc -eq 0 ] &&
		grep -q "^malloc  *devbuf  *900 " "$work/out" &&
		! grep -q "pcm_buf" "$work/out" &&
		! grep -q "^note:" "$work/out"
}

case_leak_vmstat_fails() {
	for call in -s -m -z; do
		setup
		touch "$STUB_DIR/vmstat.fail.$call"
		run -n 2 leak
		[ $rc -eq 1 ] &&
			grep -q "^FAIL snapshot before$" "$work/out" &&
			grep -q "^leak: 6 of 7 passed$" "$work/out" || return 1
		[ "$(lines "$STUB_DIR/loads")" = 5 ] || return 1
	done
}

case_leak_vmstat_no_wired_line() {
	setup
	touch "$STUB_DIR/nowired"
	run -n 2 leak
	[ $rc -eq 1 ] && grep -q "^FAIL snapshot before$" "$work/out"
}

case_leak_vmstat_fails_after() {
	setup
	echo 2 > "$STUB_DIR/fail.after"
	run -n 2 -w 0 leak
	[ $rc -eq 1 ] &&
		grep -q "^PASS snapshot before$" "$work/out" &&
		grep -q "^FAIL snapshot after$" "$work/out" &&
		! grep -q "leak verdict" "$work/out"
}

case_leak_vchiq_not_loaded() {
	setup
	rm "$STUB_DIR/loaded.vchiq"
	run -n 2 leak
	[ $rc -eq 1 ] &&
		grep -q "^FAIL vchiq loaded$" "$work/out" &&
		grep -q "^leak: 0 of 1 passed$" "$work/out" &&
		[ ! -e "$STUB_DIR/loads" ]
}

case_leak_module_without_vchiq() {
	setup
	rm "$STUB_DIR/loaded.vchiq" "$STUB_DIR/loaded.bcm2835_audio"
	run -n 2 -w 1 -m bcm2835_pwmaudio leak
	[ $rc -eq 0 ] &&
		! grep -q "vchiq loaded" "$work/out" &&
		grep -q "^PASS initial load$" "$work/out" &&
		grep -q "^leak: 7 of 7 passed$" "$work/out" &&
		[ "$(grep -c "^bcm2835_pwmaudio$" "$STUB_DIR/unloads")" = 3 ]
}

case_leak_cycle_fails() {
	setup
	echo 2 > "$STUB_DIR/play.rc"
	run -n 2 -w 1 leak
	[ $rc -eq 1 ] &&
		grep -q "^FAIL warm-up 1$" "$work/out" &&
		grep -q "^PASS leak verdict: 0 of 2 cycles" "$work/out"
}

# The warm-up cycles are not measured: growth there stays out of the verdict.
case_leak_default_warmup_unmeasured() {
	setup
	echo 10 > "$STUB_DIR/grow.w"
	run -n 3 leak
	[ $rc -eq 0 ] &&
		grep -q "^PASS warm-up 5$" "$work/out" &&
		! grep -q "warm-up 6" "$work/out" &&
		grep -q "wired +30 pages (limit 64)" "$work/out" &&
		[ "$(lines "$STUB_DIR/loads")" = 8 ]
}

case_leak_usage_documents_warmup() {
	setup
	run -w x leak
	[ $rc -eq 64 ] && grep -q -- "-w warmup" "$work/out" &&
		grep "^# -w cycles" "$script" | grep -q "default 5"
}

case_leak_no_tempdir() {
	setup
	RUN_TMPDIR=/nonexistent/dir
	run -n 1 leak
	RUN_TMPDIR=
	[ $rc -eq 1 ] && [ ! -e "$STUB_DIR/loads" ]
}

