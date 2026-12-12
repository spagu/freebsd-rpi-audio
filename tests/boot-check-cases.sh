# Cases of tests/boot-check-test.sh.  Source it after boot-check-stubs.sh.

case_all_pass() {
	setup
	run
	[ $rc -eq 0 ] &&
		grep -q "^boot-check: 7 of 7 passed$" "$work/out" &&
		grep -q "^PASS vchiq loaded$" "$work/out" &&
		grep -q "^PASS dmesg order$" "$work/out" &&
		grep -q "^dmesg line of vchiq0: 1, of pcm0: 3$" "$work/out" &&
		grep -q "^-q -m sound$" "$STUB_DIR/kldstat.args" &&
		[ ! -f "$STUB_DIR/plays" ] &&
		grep -q "^-q -n vchiq$" "$STUB_DIR/kldstat.args" &&
		grep -q "^-q -n bcm2835_audio$" "$STUB_DIR/kldstat.args"
}

case_prints_rcconf_line() {
	setup
	run
	grep -q '^to start at boot, add to /etc/rc.conf: kld_list="\${kld_list} vchiq bcm2835_audio"$' "$work/out"
}

case_kld_list_already_set() {
	setup
	echo 'kld_list="cywfm vchiq bcm2835_audio"' > "$STUB_DIR/rc.conf"
	run
	grep -q "^kld_list already holds vchiq and bcm2835_audio: cywfm vchiq bcm2835_audio$" "$work/out" &&
		! grep -q "^to start at boot" "$work/out"
}

case_kld_list_half_set() {
	setup
	echo 'kld_list="vchiq"' > "$STUB_DIR/rc.conf"
	run
	grep -q '^to start at boot, add to /etc/rc.conf: kld_list="\${kld_list} bcm2835_audio"$' "$work/out"
}

# kld_list as rc.conf writes it: single quotes, a comment and another
# variable in between, an append through ${kld_list} and $kld_list, a "+="
# line that sh(1) does not take, and a second file next to a missing one.
case_kld_list_forms() {
	setup
	printf '%s\n' '# kld_list="vchiq bcm2835_audio"' 'sshd_enable="YES"' \
	    "kld_list='cywfm'" 'kld_list="${kld_list} vchiq"' \
	    'kld_list+=" bcm2835_audio"' > "$STUB_DIR/rc.conf"
	run
	grep -q '^to start at boot, add to /etc/rc.conf: kld_list="\${kld_list} bcm2835_audio"$' "$work/out" || return 1
	echo 'kld_list="$kld_list bcm2835_audio"' > "$STUB_DIR/rc.local"
	RCCONF="$STUB_DIR/rc.conf $STUB_DIR/none $STUB_DIR/rc.local" run
	grep -q "^kld_list already holds vchiq and bcm2835_audio: cywfm vchiq bcm2835_audio$" "$work/out"
}

# fail_loaded NAME LABEL: the module is missing.
fail_loaded() {
	setup
	rm "$STUB_DIR/loaded.$1"
	run
	[ $rc -eq 1 ] &&
		grep -q "^FAIL $2 loaded$" "$work/out" &&
		grep -q "^boot-check: 6 of 7 passed$" "$work/out"
}

case_vchiq_not_loaded() { fail_loaded vchiq vchiq; }
case_audio_not_loaded() { fail_loaded bcm2835_audio bcm2835_audio; }
case_sound_not_loaded() { fail_loaded sound sound; }

case_vchiq_not_attached() {
	setup
	echo other > "$STUB_DIR/driver"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL vchiq0 attached$" "$work/out"
}

case_sysctl_fails() {
	setup
	rm "$STUB_DIR/driver"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL vchiq0 attached$" "$work/out"
}

case_no_device_node() {
	setup
	rm "$STUB_DIR/vchiq.dev"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL .*vchiq.dev exists$" "$work/out"
}

case_no_pcm() {
	setup
	echo "No devices installed." > "$STUB_DIR/sndstat"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL pcm in sndstat$" "$work/out"
}

case_sndstat_missing() {
	setup
	rm "$STUB_DIR/sndstat"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL pcm in sndstat$" "$work/out"
}

case_two_pcm_pass() {
	setup
	echo "pcm1: <other> (play/rec)" >> "$STUB_DIR/sndstat"
	run
	[ $rc -eq 0 ] && grep -q "^boot-check: 7 of 7 passed$" "$work/out"
}

case_order_wrong() {
	setup
	printf 'pcm0: <VCHIQ audio> on vchiq0\nvchiq0: <BCM2835 VCHIQ> on simplebus0\n' \
	    > "$STUB_DIR/dmesg"
	run
	[ $rc -eq 1 ] && grep -q "^FAIL dmesg order$" "$work/out" &&
		grep -q "^dmesg line of vchiq0: 2, of pcm0: 1$" "$work/out"
}

case_order_no_vchiq_line() {
	setup
	echo "pcm0: <VCHIQ audio> on vchiq0" > "$STUB_DIR/dmesg"
	run
	[ $rc -eq 1 ] && grep -q "^dmesg line of vchiq0: none, of pcm0: 1$" "$work/out"
}

case_order_no_pcm_line() {
	setup
	echo "vchiq0: <BCM2835 VCHIQ> on simplebus0" > "$STUB_DIR/dmesg"
	run
	[ $rc -eq 1 ] && grep -q "^dmesg line of vchiq0: 1, of pcm0: none$" "$work/out"
}

case_unit_option() {
	setup
	echo "pcm1: <VCHIQ audio> on vchiq0" >> "$STUB_DIR/dmesg"
	run -u 1
	[ $rc -eq 0 ] && grep -q "^dmesg line of vchiq0: 1, of pcm1: 4$" "$work/out"
}

case_tone_passes() {
	setup
	run -p -s 2 -u 0
	[ $rc -eq 0 ] &&
		grep -q "^PASS tone$" "$work/out" &&
		grep -q "^boot-check: 8 of 8 passed$" "$work/out" &&
		grep -q "^-u 0 -s 2$" "$STUB_DIR/plays" &&
		[ "$(lines "$STUB_DIR/plays")" = 1 ]
}

case_tone_fails() {
	setup
	echo 2 > "$STUB_DIR/play.rc"
	run -p
	[ $rc -eq 1 ] &&
		grep -q "^FAIL tone$" "$work/out" &&
		grep -q "^boot-check: 7 of 8 passed$" "$work/out" &&
		grep -q "^-u 0 -s 1$" "$STUB_DIR/plays"
}

case_everything_fails() {
	setup
	rm "$STUB_DIR"/loaded.* "$STUB_DIR/driver" "$STUB_DIR/vchiq.dev"
	echo "No devices installed." > "$STUB_DIR/sndstat"
	: > "$STUB_DIR/dmesg"
	run
	[ $rc -eq 1 ] && grep -q "^boot-check: 0 of 7 passed$" "$work/out"
}

case_reads_only() {
	setup
	run -p
	# Only kldstat -q is called; nothing is loaded or set.
	! grep -qv "^-q -[nm] " "$STUB_DIR/kldstat.args"
}

case_bad_arguments() {
	setup
	for args in "bogus" "-u x" "-u ''" "-s x" "-s ''" "-z" "-p extra"; do
		# shellcheck disable=SC2086
		eval run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:" "$work/out" || return 1
	done
}
