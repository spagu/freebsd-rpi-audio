# Stubs and helpers of tests/play-test-test.sh.  Source it with $work (a
# scratch directory) and $script (tools/play-test.sh) set and the counters
# total and passed initialised; it only defines functions and writes the
# stub commands into $work.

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
