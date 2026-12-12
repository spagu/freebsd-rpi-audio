# Cases of tests/cycle-test-test.sh for the refuse, cycles and playing modes
# and for bad arguments.  Source it after cycle-test-stubs.sh.

case_refuse_passes() {
	setup
	run refuse
	[ $rc -eq 0 ] &&
		grep -q "^refuse: 6 of 6 passed$" "$work/out" &&
		grep -q "^-f vchiq$" "$STUB_DIR/unloads" &&
		[ "$(lines "$STUB_DIR/unloads")" = 4 ] &&
		grep -q "^detach vchiq0$" "$STUB_DIR/devctl"
}

case_refuse_fails_when_vchiq_goes() {
	setup
	rm "$STUB_DIR/refuse.vchiq"
	run refuse
	[ $rc -eq 1 ] &&
		grep -q "^FAIL kldunload vchiq (1)$" "$work/out" &&
		grep -q "^FAIL vchiq still loaded$" "$work/out" &&
		grep -q "^refuse: 0 of 6 passed$" "$work/out"
}

case_cycles_pass() {
	setup
	run -n 3 cycles
	[ $rc -eq 0 ] &&
		grep -q "^cycles: 3 of 3 passed$" "$work/out" &&
		[ "$(lines "$STUB_DIR/loads")" = 3 ] &&
		grep -q "^-u 0 -s 1$" "$STUB_DIR/plays" &&
		! grep -q "initial load" "$work/out"
}

case_cycles_initial_load() {
	setup
	rm "$STUB_DIR/loaded.bcm2835_audio"
	run -n 2 -a /root/x/bcm2835_audio.ko cycles
	[ $rc -eq 0 ] &&
		grep -q "^PASS initial load$" "$work/out" &&
		grep -q "^cycles: 3 of 3 passed$" "$work/out" &&
		grep -q "^/root/x/bcm2835_audio.ko$" "$STUB_DIR/loads"
}

case_cycles_output_unit_seconds() {
	setup
	run -n 1 -o jack -u 1 -s 2 cycles
	[ $rc -eq 0 ] &&
		grep -q "^-u 1 -o jack -s 2$" "$STUB_DIR/plays"
}

case_cycles_second_pcm_fails() {
	setup
	echo "pcm1: <VCHIQ audio> (play)" >> "$STUB_DIR/sndstat"
	run -n 2 cycles
	[ $rc -eq 1 ] &&
		grep -q "^cycles: 0 of 2 passed$" "$work/out" &&
		[ ! -e "$STUB_DIR/plays" ]
}

case_cycles_play_fails() {
	setup
	echo 2 > "$STUB_DIR/play.rc"
	run -n 2 cycles
	[ $rc -eq 1 ] && grep -q "^FAIL cycle 2$" "$work/out"
}

case_cycles_no_pcm_waits_10s() {
	setup
	touch "$STUB_DIR/nopcm"
	run -n 1 cycles
	[ $rc -eq 1 ] &&
		[ "$(lines "$STUB_DIR/sleeps")" = 20 ] &&
		grep -q "^FAIL cycle 1$" "$work/out"
}

case_cycles_load_fails() {
	setup
	touch "$STUB_DIR/loadfail"
	run -n 1 cycles
	[ $rc -eq 1 ] && grep -q "^cycles: 0 of 1 passed$" "$work/out"
}

case_cycles_unload_fails() {
	setup
	touch "$STUB_DIR/refuse.bcm2835_audio"
	run -n 1 cycles
	[ $rc -eq 1 ] && [ ! -e "$STUB_DIR/loads" ]
}

case_playing_pass() {
	setup
	run -n 2 playing
	[ $rc -eq 0 ] &&
		grep -q "^playing: 2 of 2 passed$" "$work/out" &&
		[ "$(grep -c "unload during playback: done" "$work/out")" = 2 ] &&
		grep -q "^player exit status 0$" "$work/out" &&
		grep -q "^-d /dev/dsp tone 440 10$" "$STUB_DIR/melody.args"
}

case_playing_busy_retried() {
	setup
	touch "$STUB_DIR/busy.bcm2835_audio"
	run -n 1 playing
	[ $rc -eq 0 ] &&
		grep -q "refused, retried after the player" "$work/out" &&
		[ "$(lines "$STUB_DIR/unloads")" = 2 ]
}

case_playing_refused_fails() {
	setup
	touch "$STUB_DIR/refuse.bcm2835_audio"
	run -n 1 playing
	[ $rc -eq 1 ] && grep -q "^FAIL playing 1$" "$work/out"
}

case_cycles_module_option() {
	setup
	rm "$STUB_DIR/loaded.bcm2835_audio"
	touch "$STUB_DIR/loaded.bcm2835_pwmaudio"
	run -n 2 -m bcm2835_pwmaudio cycles
	[ $rc -eq 0 ] &&
		grep -q "^cycles: 2 of 2 passed$" "$work/out" &&
		[ "$(grep -c "^bcm2835_pwmaudio$" "$STUB_DIR/unloads")" = 2 ] &&
		[ "$(grep -c "^bcm2835_pwmaudio$" "$STUB_DIR/loads")" = 2 ]
}

case_playing_module_and_path() {
	setup
	rm "$STUB_DIR/loaded.bcm2835_audio"
	run -n 1 -m bcm2835_pwmaudio -a /root/p/bcm2835_pwmaudio.ko playing
	[ $rc -eq 0 ] &&
		grep -q "^PASS initial load$" "$work/out" &&
		grep -q "^playing: 2 of 2 passed$" "$work/out" &&
		grep -q "^bcm2835_pwmaudio$" "$STUB_DIR/unloads" &&
		[ "$(grep -c "^/root/p/bcm2835_pwmaudio.ko$" "$STUB_DIR/loads")" = 2 ]
}

case_bad_arguments() {
	setup
	for args in "" "bogus" "refuse extra" "-n 0 cycles" "-n x cycles" \
	    "-u x cycles" "-o foo cycles" "-z cycles" "-w x leak" "-t x leak" \
	    "-t" "-p" "-w -1 leak" "-m '' cycles" "-m a/b cycles" \
	    "-m X cycles"; do
		# shellcheck disable=SC2086
		run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:" "$work/out" || return 1
	done
}

