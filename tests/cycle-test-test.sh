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
# Growth switches: grow.m and grow.z add one per load, grow.w adds its content.
[ -f "$w/grow.m" ] && echo . >> "$w/gm"
[ -f "$w/grow.z" ] && echo . >> "$w/gz"
[ -f "$w/grow.w" ] && echo $(( $(cat "$w/gw" 2>/dev/null || echo 0) + $(cat "$w/grow.w") )) > "$w/gw"
exit 0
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
# vmstat -s, -m and -z in the formats of vmstat(8).  vmstat.fail.X fails
# call X, fail.after makes every call fail from that many loads on, nowired
# drops the wired line, drop.m drops the vchiq row once a load happened.
cat > "$work/vmstat" <<'EOF'
#!/bin/sh
w=$STUB_DIR
[ -f "$w/vmstat.fail.$1" ] && exit 1
v() { if [ -f "$w/$1" ]; then wc -l < "$w/$1" | tr -d ' '; else echo 0; fi; }
n=$(v loads)
[ -f "$w/fail.after" ] && [ "$n" -ge "$(cat "$w/fail.after")" ] && exit 1
gw=0; [ -f "$w/gw" ] && gw=$(cat "$w/gw")
case $1 in
-s)
	echo "      500 pages active"
	[ -f "$w/nowired" ] || echo "    $((10000 + gw)) pages wired down"
	;;
-m)
	echo "         Type InUse MemUse Requests  Size(s)"
	if [ ! -f "$w/drop.m" ] || [ "$n" -eq 0 ]; then
		echo "        vchiq     10     2K       30  16,32"
	fi
	echo "     pcm buf $((5 + $(v gm)))     1K       30  64"
	echo "       devbuf    900   100K     5000  16,32,64"
	echo "      vchiq_x      0     0K        0"
	;;
-z)
	echo "ITEM                   SIZE  LIMIT     USED     FREE      REQ     FAIL SLEEP XDOMAIN"
	echo "UMA Kegs:               384,      0,     100,       5,     200,      0,     0,      0"
	echo "busdma bounce:         4096,      0,  $((2 + $(v gz))),       1,      10,      0,     0,      0"
	echo "bogus pcm:               12"
	;;
esac
EOF
chmod +x "$work/vmstat" "$work/kldload" "$work/kldunload" "$work/kldstat" "$work/devctl" \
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
	    VMSTAT=$work/vmstat TMPDIR=${RUN_TMPDIR:-${TMPDIR:-/tmp}} \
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

case_leak_clean() {
	setup
	run -n 3 leak
	[ $rc -eq 0 ] &&
		grep -q "^PASS leak verdict: 3 of 3 cycles, no type or zone grew, wired +0 pages (limit 64)$" "$work/out" &&
		grep -q "^leak: 10 of 10 passed$" "$work/out" &&
		grep -q "^PASS warm-up 3$" "$work/out" &&
		! grep -q "initial load" "$work/out" &&
		[ "$(lines "$STUB_DIR/loads")" = 6 ] &&
		grep -q "^malloc  *vchiq  *10  *10  *+0  *+0$" "$work/out" &&
		grep -q "^malloc  *pcm_buf  *5  *5 " "$work/out" &&
		grep -q "^zone  *busdma_bounce  *2  *2 " "$work/out" &&
		! grep -q "devbuf\|UMA_Kegs\|bogus" "$work/out"
}

case_leak_default_count() {
	setup
	run leak
	[ $rc -eq 0 ] &&
		grep -q "^leak: 107 of 107 passed$" "$work/out" &&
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
		grep -q "^wired  *pages  *10090  *10180  *+90 " "$work/out" &&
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
			grep -q "^leak: 4 of 5 passed$" "$work/out" || return 1
		[ "$(lines "$STUB_DIR/loads")" = 3 ] || return 1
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

case_leak_cycle_fails() {
	setup
	echo 2 > "$STUB_DIR/play.rc"
	run -n 2 -w 1 leak
	[ $rc -eq 1 ] &&
		grep -q "^FAIL warm-up 1$" "$work/out" &&
		grep -q "^PASS leak verdict: 0 of 2 cycles" "$work/out"
}

case_leak_no_tempdir() {
	setup
	RUN_TMPDIR=/nonexistent/dir
	run -n 1 leak
	RUN_TMPDIR=
	[ $rc -eq 1 ] && [ ! -e "$STUB_DIR/loads" ]
}

case_bad_arguments() {
	setup
	for args in "" "bogus" "refuse extra" "-n 0 cycles" "-n x cycles" \
	    "-u x cycles" "-o foo cycles" "-z cycles" "-w x leak" "-t x leak" \
	    "-t" "-p" "-w -1 leak"; do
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
    case_playing_refused_fails case_leak_clean case_leak_default_count \
    case_leak_initial_load_and_warmup_option case_leak_malloc_grows \
    case_leak_zone_grows case_leak_wired_over_threshold \
    case_leak_wired_under_threshold case_leak_threshold_option \
    case_leak_missing_type_in_after case_leak_no_type_matches \
    case_leak_pattern_option case_leak_vmstat_fails \
    case_leak_vmstat_no_wired_line case_leak_vmstat_fails_after \
    case_leak_vchiq_not_loaded case_leak_cycle_fails case_leak_no_tempdir \
    case_bad_arguments; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
