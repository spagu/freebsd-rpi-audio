#!/bin/sh
# Host tests for tools/boot-check.sh.  kldstat, sysctl, dmesg, sysrc and
# play-test.sh are stubs, and /dev/sndstat and /dev/vchiq are plain files,
# so no board and no root are needed.  Prints PASS/FAIL per case and
# "N of M passed" at the end; exit status is non-zero if any case failed.
#
#   sh tests/boot-check-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/boot-check.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/boot-check-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

# State lives in $STUB_DIR: loaded.NAME marks a loaded module, driver holds
# the answer of dev.vchiq.0.%driver, dmesg and kldlist are the texts the
# stubs print, play.rc is the status of the tone.
cat > "$work/kldstat" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/kldstat.args"
[ -f "$STUB_DIR/loaded.$3" ]
EOF
cat > "$work/sysctl" <<'EOF'
#!/bin/sh
[ -f "$STUB_DIR/driver" ] && cat "$STUB_DIR/driver"
EOF
cat > "$work/dmesg" <<'EOF'
#!/bin/sh
cat "$STUB_DIR/dmesg"
EOF
cat > "$work/sysrc" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/sysrc.args"
[ -f "$STUB_DIR/kldlist" ] && cat "$STUB_DIR/kldlist"
EOF
cat > "$work/playtest" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/plays"
exit "$(cat "$STUB_DIR/play.rc")"
EOF
chmod +x "$work/kldstat" "$work/sysctl" "$work/dmesg" "$work/sysrc" \
    "$work/playtest"

# Fresh state: a good boot, nothing in kld_list.
setup() {
	rm -rf "$work/state"
	mkdir -p "$work/state"
	STUB_DIR=$work/state
	export STUB_DIR
	touch "$STUB_DIR/loaded.vchiq" "$STUB_DIR/loaded.bcm2835_audio" \
	    "$STUB_DIR/loaded.sound" "$STUB_DIR/vchiq.dev"
	echo vchiq > "$STUB_DIR/driver"
	echo 0 > "$STUB_DIR/play.rc"
	printf 'Installed devices:\npcm0: <VCHIQ audio> (play) default\n' \
	    > "$STUB_DIR/sndstat"
	printf 'vchiq0: <BCM2835 VCHIQ> on simplebus0\nvchiq: local ver 8\npcm0: <VCHIQ audio> on vchiq0\n' \
	    > "$STUB_DIR/dmesg"
}

# run ARGS...: runs the script with the stubs; output in $work/out, status in $rc.
run() {
	KLDSTAT=$work/kldstat SYSCTL=$work/sysctl DMESG=$work/dmesg \
	    SYSRC=$work/sysrc PLAYTEST=$work/playtest \
	    SNDSTAT=$STUB_DIR/sndstat VCHIQDEV=$STUB_DIR/vchiq.dev \
	    sh "$script" "$@" >"$work/out" 2>&1
	rc=$?
}

lines() {
	if [ -f "$1" ]; then wc -l < "$1" | tr -d ' '; else echo 0; fi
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

case_prints_sysrc_line() {
	setup
	run
	grep -q '^to start at boot, run as root: sysrc kld_list+="vchiq bcm2835_audio"$' "$work/out" &&
		[ "$(cat "$STUB_DIR/sysrc.args")" = "-n kld_list" ]
}

case_kld_list_already_set() {
	setup
	echo "cywfm vchiq bcm2835_audio" > "$STUB_DIR/kldlist"
	run
	grep -q "^kld_list already holds vchiq and bcm2835_audio: cywfm vchiq bcm2835_audio$" "$work/out" &&
		! grep -q "^to start at boot" "$work/out"
}

case_kld_list_half_set() {
	setup
	echo "vchiq" > "$STUB_DIR/kldlist"
	run
	grep -q "^to start at boot" "$work/out"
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
	# Only kldstat -q and sysrc -n are called; nothing is loaded or set.
	! grep -qv "^-q -[nm] " "$STUB_DIR/kldstat.args" &&
		[ "$(cat "$STUB_DIR/sysrc.args")" = "-n kld_list" ]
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

for c in case_all_pass case_prints_sysrc_line case_kld_list_already_set \
    case_kld_list_half_set case_vchiq_not_loaded case_audio_not_loaded \
    case_sound_not_loaded case_vchiq_not_attached case_sysctl_fails \
    case_no_device_node case_no_pcm case_sndstat_missing case_two_pcm_pass \
    case_order_wrong case_order_no_vchiq_line case_order_no_pcm_line \
    case_unit_option case_tone_passes case_tone_fails \
    case_everything_fails case_reads_only case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
