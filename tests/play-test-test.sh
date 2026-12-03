#!/bin/sh
# Host tests for tools/play-test.sh.  sysctl and melody are replaced by
# stubs through SYSCTL and MELODY, so no board and no root are needed.
# Prints PASS/FAIL per case and "N of M passed" at the end; exit status is
# non-zero if any case failed.
#
#   sh tests/play-test-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/play-test.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/play-test-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

# Stub sysctl: "-n dev.pcm.U.NAME" prints the counter from $work/state.NAME
# (and, when melody ran, adds the growth files); "dev.pcm.U.dest=V" is logged.
cat > "$work/sysctl" <<'EOF'
#!/bin/sh
w=$STUB_DIR
if [ "$1" = "-n" ]; then
	name=${2##*.}
	[ -f "$w/missing.$name" ] && exit 1
	[ -f "$w/garbage.$name" ] && { echo "n/a"; exit 0; }
	base=$(cat "$w/base.$name")
	grow=0
	[ -f "$w/ran" ] && grow=$(cat "$w/grow.$name")
	echo "$2" >> "$w/reads"
	echo $((base + grow))
	exit 0
fi
[ -f "$w/setfail" ] && exit 1
echo "$1" >> "$w/sets"
EOF
# Stub melody: logs its arguments, marks that it ran, exits with $w/melody.rc.
cat > "$work/melody" <<'EOF'
#!/bin/sh
w=$STUB_DIR
echo "$*" >> "$w/melody.args"
touch "$w/ran"
exit "$(cat "$w/melody.rc")"
EOF
chmod +x "$work/sysctl" "$work/melody"

# Fresh state: counters start at 100; running melody grows callbacks by 529.
setup() {
	rm -rf "$work/state"
	mkdir -p "$work/state"
	STUB_DIR=$work/state
	export STUB_DIR
	for n in callbacks underruns submitted retrieved; do
		echo 100 > "$STUB_DIR/base.$n"
		echo 0 > "$STUB_DIR/grow.$n"
	done
	echo 529 > "$STUB_DIR/grow.callbacks"
	echo 530 > "$STUB_DIR/grow.submitted"
	echo 529 > "$STUB_DIR/grow.retrieved"
	echo 0 > "$STUB_DIR/melody.rc"
}

# run ARGS...: runs the script with the stubs; output in $work/out, status in $rc.
run() {
	SYSCTL=$work/sysctl MELODY=$work/melody sh "$script" "$@" >"$work/out" 2>&1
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

case_success() {
	setup
	run
	[ $rc -eq 0 ] &&
		grep -q "callbacks +529, underruns +0, submitted +530, retrieved +529" "$work/out" &&
		grep -q "PASS" "$work/out" &&
		grep -q "^-d /dev/dsp tone 440 3$" "$STUB_DIR/melody.args" &&
		[ ! -e "$STUB_DIR/sets" ]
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

for c in case_success case_underruns_reported_not_fatal case_no_callbacks_growth \
	case_melody_fails case_melody_fails_without_growth case_output_jack \
	case_output_hdmi_auto_unit case_options_passed_to_melody \
	case_dest_set_fails case_counter_missing case_counter_not_numeric \
	case_counter_missing_after case_bad_arguments case_listen_mode \
	case_listen_mode_tone_fails case_listen_mode_tune_fails \
	case_listen_with_output; do
	run_case "$c"
done

echo "$passed of $total passed"
[ "$passed" -eq "$total" ]
