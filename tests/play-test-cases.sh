# Cases of tests/play-test-test.sh.  Source it after play-test-stubs.sh.

case_success() {
	setup
	run
	[ $rc -eq 0 ] &&
		grep -q "callbacks +529, underruns +0, last stream: submitted 630, retrieved 629" "$work/out" &&
		grep -q "PASS" "$work/out" &&
		grep -q "^-d /dev/dsp tone 440 3$" "$STUB_DIR/melody.args" &&
		[ ! -e "$STUB_DIR/sets" ]
}

# The stream counters restart at 0: what is printed is the value after the
# tone, never a negative growth.
case_stream_counters_restart() {
	setup
	echo 668000 > "$STUB_DIR/base.submitted"
	echo 630744 > "$STUB_DIR/base.retrieved"
	echo -667000 > "$STUB_DIR/grow.submitted"
	echo -629800 > "$STUB_DIR/grow.retrieved"
	run
	[ $rc -eq 0 ] &&
		grep -q "last stream: submitted 1000, retrieved 944" "$work/out" &&
		! grep -q -- "+-" "$work/out"
}

case_underruns_reported_not_fatal() {
	setup
	echo 2 > "$STUB_DIR/grow.underruns"
	run
	[ $rc -eq 0 ] && grep -q "underruns +2" "$work/out"
}

case_no_callbacks_growth() {
	setup
	echo 0 > "$STUB_DIR/grow.callbacks"
	run
	[ $rc -eq 2 ] && grep -q "callbacks +0" "$work/out" && grep -q "did not grow" "$work/out"
}

case_melody_fails() {
	setup
	echo 1 > "$STUB_DIR/melody.rc"
	run
	[ $rc -eq 1 ] && grep -q "melody exited with status 1" "$work/out" &&
		grep -q "callbacks +529" "$work/out"
}

case_melody_fails_without_growth() {
	setup
	echo 1 > "$STUB_DIR/melody.rc"
	echo 0 > "$STUB_DIR/grow.callbacks"
	run
	[ $rc -eq 1 ]
}

case_output_jack() {
	setup
	run -o jack
	[ $rc -eq 0 ] && [ "$(cat "$STUB_DIR/sets")" = "dev.pcm.0.dest=1" ]
}

case_output_hdmi_auto_unit() {
	setup
	run -u 3 -o hdmi
	r1=$rc
	s1=$(cat "$STUB_DIR/sets")
	setup
	run -o auto
	[ $r1 -eq 0 ] && [ "$s1" = "dev.pcm.3.dest=2" ] && [ $rc -eq 0 ] &&
		[ "$(cat "$STUB_DIR/sets")" = "dev.pcm.0.dest=0" ]
}

case_options_passed_to_melody() {
	setup
	run -d /dev/dsp1 -s 7 -u 2
	[ $rc -eq 0 ] && grep -q "^-d /dev/dsp1 tone 440 7$" "$STUB_DIR/melody.args" &&
		grep -q "dev.pcm.2.callbacks" "$STUB_DIR/reads"
}

case_dest_set_fails() {
	setup
	touch "$STUB_DIR/setfail"
	run -o jack
	[ $rc -eq 69 ] && grep -q "cannot set" "$work/out" && [ ! -e "$STUB_DIR/ran" ]
}

case_counter_missing() {
	setup
	touch "$STUB_DIR/missing.underruns"
	run
	[ $rc -eq 69 ] && grep -q "cannot read dev.pcm.0.underruns" "$work/out" &&
		[ ! -e "$STUB_DIR/ran" ]
}

case_counter_not_numeric() {
	setup
	touch "$STUB_DIR/garbage.callbacks"
	run
	[ $rc -eq 69 ]
}

case_counter_missing_after() {
	# The counter disappears while melody runs (module unloaded).
	setup
	cat > "$work/melody2" <<'EOF'
#!/bin/sh
touch "$STUB_DIR/ran" "$STUB_DIR/missing.retrieved"
exit 0
EOF
	chmod +x "$work/melody2"
	SYSCTL=$work/sysctl MELODY=$work/melody2 sh "$script" >"$work/out" 2>&1
	rc=$?
	[ $rc -eq 69 ] && grep -q "cannot read dev.pcm.0.retrieved" "$work/out"
}

case_bad_arguments() {
	setup
	run -x; r1=$rc
	run -o speaker; r2=$rc
	run -u abc; r3=$rc
	run -u ""; r4=$rc
	run -s 1x; r5=$rc
	run -s ""; r6=$rc
	run extra; r7=$rc
	[ $r1 -eq 64 ] && [ $r2 -eq 64 ] && [ $r3 -eq 64 ] && [ $r4 -eq 64 ] &&
		[ $r5 -eq 64 ] && [ $r6 -eq 64 ] && [ $r7 -eq 64 ] &&
		grep -q usage "$work/out" && [ ! -e "$STUB_DIR/ran" ]
}

case_listen_mode() {
	setup
	run -l
	[ $rc -eq 0 ] && grep -q "You should hear: a steady 440 Hz" "$work/out" &&
		grep -q "You should hear: a short" "$work/out" &&
		grep -q "^-d /dev/dsp tone 440 3$" "$STUB_DIR/melody.args" &&
		grep -q "^-d /dev/dsp tune$" "$STUB_DIR/melody.args" &&
		[ ! -e "$STUB_DIR/reads" ]
}

case_listen_mode_tone_fails() {
	setup
	echo 1 > "$STUB_DIR/melody.rc"
	run -l
	[ $rc -eq 1 ] && [ "$(wc -l < "$STUB_DIR/melody.args")" -eq 1 ]
}

case_listen_mode_tune_fails() {
	setup
	cat > "$work/melody3" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/melody.args"
[ "$3" = tune ] && exit 1
exit 0
EOF
	chmod +x "$work/melody3"
	SYSCTL=$work/sysctl MELODY=$work/melody3 sh "$script" -l >"$work/out" 2>&1
	rc=$?
	[ $rc -eq 1 ] && ! grep -q "finished" "$work/out"
}

case_listen_with_output() {
	setup
	run -l -o hdmi
	[ $rc -eq 0 ] && [ "$(cat "$STUB_DIR/sets")" = "dev.pcm.0.dest=2" ]
}
