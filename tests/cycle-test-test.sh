#!/bin/sh
# Host tests for tools/cycle-test.sh.  kldload, kldunload, kldstat, devctl,
# sysctl, play-test.sh, melody and sleep are stubs, and /dev/sndstat is a
# file, so no board and no root are needed.  Prints PASS/FAIL per case and
# "N of M passed" at the end; exit status is non-zero if any case failed.
#
#   sh tests/cycle-test-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/cycle-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/cycle-test-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

# Module state lives in $STUB_DIR: loaded.NAME marks a loaded module,
# refuse.NAME makes every unload fail, busy.NAME makes the next one fail.
cat > "$work/kldload" <<'EOF'
#!/bin/sh
w=$STUB_DIR
echo "$*" >> "$w/loads"
[ -f "$w/loadfail" ] && exit 1
touch "$w/loaded.bcm2835_audio"
EOF
cat > "$work/kldunload" <<'EOF'
#!/bin/sh
w=$STUB_DIR
echo "$*" >> "$w/unloads"
[ "$1" = "-f" ] && shift
[ -f "$w/refuse.$1" ] && exit 1
[ -f "$w/busy.$1" ] && { rm "$w/busy.$1"; exit 1; }
rm -f "$w/loaded.$1"
EOF
cat > "$work/kldstat" <<'EOF'
#!/bin/sh
[ -f "$STUB_DIR/loaded.$3" ]
EOF
cat > "$work/devctl" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/devctl"
[ -f "$STUB_DIR/refuse.vchiq" ] && exit 1
exit 0
EOF
cat > "$work/sysctl" <<'EOF'
#!/bin/sh
[ -f "$STUB_DIR/loaded.bcm2835_audio" ] && [ ! -f "$STUB_DIR/nopcm" ]
EOF
cat > "$work/playtest" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/plays"
exit "$(cat "$STUB_DIR/play.rc")"
EOF
cat > "$work/melody" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/melody.args"
EOF
cat > "$work/sleep" <<'EOF'
#!/bin/sh
echo "$1" >> "$STUB_DIR/sleeps"
EOF
chmod +x "$work/kldload" "$work/kldunload" "$work/kldstat" "$work/devctl" \
    "$work/sysctl" "$work/playtest" "$work/melody" "$work/sleep"

# Fresh state: vchiq and bcm2835_audio loaded, vchiq refuses to go, one pcm.
setup() {
	rm -rf "$work/state"
	mkdir -p "$work/state"
	STUB_DIR=$work/state
	export STUB_DIR
	touch "$STUB_DIR/loaded.vchiq" "$STUB_DIR/loaded.bcm2835_audio" \
	    "$STUB_DIR/refuse.vchiq"
	echo 0 > "$STUB_DIR/play.rc"
	printf 'Installed devices:\npcm0: <VCHIQ audio> (play) default\n' \
	    > "$STUB_DIR/sndstat"
}

# run ARGS...: runs the script with the stubs; output in $work/out, status in $rc.
run() {
	KLDLOAD=$work/kldload KLDUNLOAD=$work/kldunload KLDSTAT=$work/kldstat \
	    DEVCTL=$work/devctl SYSCTL=$work/sysctl PLAYTEST=$work/playtest \
	    MELODY=$work/melody SNDSTAT=$STUB_DIR/sndstat SLEEP=$work/sleep \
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

case_bad_arguments() {
	setup
	for args in "" "bogus" "refuse extra" "-n 0 cycles" "-n x cycles" \
	    "-u x cycles" "-o foo cycles" "-z cycles"; do
		# shellcheck disable=SC2086
		run $args
		[ $rc -eq 64 ] || return 1
		grep -q "^usage:" "$work/out" || return 1
	done
}

for c in case_refuse_passes case_refuse_fails_when_vchiq_goes \
    case_cycles_pass case_cycles_initial_load case_cycles_output_unit_seconds \
    case_cycles_second_pcm_fails case_cycles_play_fails \
    case_cycles_no_pcm_waits_10s case_cycles_load_fails \
    case_cycles_unload_fails case_playing_pass case_playing_busy_retried \
    case_playing_refused_fails case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
