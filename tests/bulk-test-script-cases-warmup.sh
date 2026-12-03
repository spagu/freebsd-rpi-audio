# Warm-up cases of tests/bulk-test-script-test.sh.  Source it after
# bulk-test-script-stubs.sh.  The stub client logs "warm ..." for a call
# before the first memory snapshot and "measured ..." for one after it.

case_warmup_before_snapshot() {
	setup
	run run
	[ $rc -eq 0 ] &&
		[ "$(sed -n 1p "$STUB_DIR/client.order")" = "warm -m run -p quick -r 1 -s echo -t 10" ] &&
		[ "$(sed -n 2p "$STUB_DIR/client.order")" = "measured -m run -p quick -r 1 -s echo -t 10" ] &&
		grep -q "^warm-up 1 of 1: ok$" "$work/out"
}

# The first run after boot grows the busdma pool; the warm-up takes that
# growth, so the measured run sees none.
case_warmup_hides_pool_growth() {
	setup
	run run
	grep -q "^bounce pool pages of the 1 GiB zone: 4096 before, 4096 after$" "$work/out"
}

case_warmup_disabled() {
	setup
	run -c 0 run
	[ $rc -eq 0 ] &&
		[ "$(wc -l < "$STUB_DIR/client.order")" -eq 1 ] &&
		grep -q "^measured " "$STUB_DIR/client.order" &&
		grep -q "^run: 4 of 4 passed$" "$work/out" &&
		! grep -q "^warm-up" "$work/out"
}

case_warmup_count() {
	setup
	run -c 2 -p full -r 3 -x run
	[ "$(grep -c '^warm -m run -p quick -r 1 -s echo -t 10 -x$' "$STUB_DIR/client.order")" -eq 2 ] &&
		grep -q "^measured -m run -p full -r 3 -s echo -t 10 -x$" "$STUB_DIR/client.order" &&
		grep -q "^warm-up 2 of 2: ok$" "$work/out"
}

case_warmup_abort() {
	setup
	run -a 4 abort
	[ $rc -eq 0 ] &&
		grep -q "^warm -m abort -a 1 -s echo -t 10 *$" "$STUB_DIR/client.order" &&
		grep -q "^measured -m abort -a 4 -s echo -t 10 *$" "$STUB_DIR/client.order" &&
		grep -q "^abort: 4 of 4 passed$" "$work/out"
}

case_warmup_probe_none() {
	setup
	run probe
	[ "$(wc -l < "$STUB_DIR/client.order")" -eq 1 ] && ! grep -q "^warm-up" "$work/out"
}

# A failed warm-up is shown, not counted: the measured run is the verdict.
case_warmup_failure_not_counted() {
	setup
	echo 1 > "$STUB_DIR/client.rc"
	run run
	grep -q "^warm-up 1 of 1: failed$" "$work/out" &&
		grep -q "^run: 3 of 4 passed$" "$work/out"
}

case_pool_line() {
	setup
	echo 0 > "$STUB_DIR/bpages.before"
	echo 4096 > "$STUB_DIR/bpages.after"
	run -c 0 run
	grep -q "^bounce pool pages of the 1 GiB zone: 0 before, 4096 after$" "$work/out"
}

case_pool_line_absent() {
	setup
	touch "$STUB_DIR/nobpages"
	run run
	[ $rc -eq 0 ] && ! grep -q "^bounce pool pages" "$work/out"
}

case_warmup_bad_count() {
	setup
	for args in "-c x run" "-c -1 run" "-c run"; do
		# shellcheck disable=SC2086
		run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:.*-c warmups" "$work/out" || return 1
	done
}
