# Stubs and helpers of tests/bulk-test-script-test.sh.  Source it with $work (a
# scratch directory) and $script (tools/bulk-test.sh) set and the counters
# total and passed initialised; it only defines functions and writes the
# stub commands into $work.

cat > "$work/client" <<'EOF'
#!/bin/sh
echo "$*" >> "$STUB_DIR/client.args"
# A call before the first snapshot is the warm-up: it leaves the phase alone.
if [ -f "$STUB_DIR/snapped" ]; then
	echo "measured $*" >> "$STUB_DIR/client.order"
	echo after > "$STUB_DIR/phase"
else
	echo "warm $*" >> "$STUB_DIR/client.order"
fi
exit "$(cat "$STUB_DIR/client.rc")"
EOF
cat > "$work/vmstat" <<'EOF'
#!/bin/sh
phase=$(cat "$STUB_DIR/phase")
touch "$STUB_DIR/snapped"
cat "$STUB_DIR/vmstat$1.$phase" 2>/dev/null
exit 0
EOF
cat > "$work/sysctl" <<'EOF'
#!/bin/sh
phase=$(cat "$STUB_DIR/phase")
if [ "$1" = "-n" ] && [ "$2" = hw.vchiq.bulk_lowaddr ]; then
	[ -f "$STUB_DIR/lowaddr" ] && cat "$STUB_DIR/lowaddr" && exit 0
	exit 1
elif [ "$1" = "-n" ] && [ "${2##*.}" = total_bpages ]; then
	[ -f "$STUB_DIR/nobpages" ] && exit 1
	case $2 in
	hw.busdma.zone2.*) echo "$(cat "$STUB_DIR/bpages2.$phase")" ;;
	*) echo "$(cat "$STUB_DIR/bpages.$phase")" ;;
	esac
elif [ "$1" = "-n" ]; then
	case $2 in
	hw.busdma.zone2.*) echo "$(cat "$STUB_DIR/bounced2.$phase")" ;;
	*) echo "$(cat "$STUB_DIR/bounced.$phase")" ;;
	esac
elif [ -f "$STUB_DIR/nozone" ]; then
	echo "hw.busdma.zone0.lowaddr: 0xffffffff"
else
	echo "hw.busdma.zone0.lowaddr: 0xffffffff"
	echo "hw.busdma.zone1.lowaddr: 0x3fffffff"
	[ -f "$STUB_DIR/zone2" ] && echo "hw.busdma.zone2.lowaddr: 0x31dfffff"
fi
EOF
cat > "$work/sleep" <<'EOF'
#!/bin/sh
echo "$1" >> "$STUB_DIR/sleeps"
EOF
chmod +x "$work/client" "$work/vmstat" "$work/sysctl" "$work/sleep"

# Fresh state: the counters are the same before and after.
setup() {
	rm -rf "$work/state"
	mkdir -p "$work/state"
	STUB_DIR=$work/state
	export STUB_DIR
	echo before > "$STUB_DIR/phase"
	echo 0 > "$STUB_DIR/client.rc"
	for ph in before after; do
		printf '   1000 pages wired down\n    500 pages free\n' > "$STUB_DIR/vmstat-s.$ph"
		printf 'vcpagelist 0 0K 12 64\nVCHI 7 3K 107 64\nfoo 1 1K 1 1\n' > "$STUB_DIR/vmstat-m.$ph"
		printf 'vchiq_zone:  64, 0, 2, 5, 100, 0, 0\n' > "$STUB_DIR/vmstat-z.$ph"
		echo 10 > "$STUB_DIR/bounced.$ph"
		echo 4096 > "$STUB_DIR/bpages.$ph"
		echo 4096 > "$STUB_DIR/bpages2.$ph"
		echo 100 > "$STUB_DIR/bounced2.$ph"
	done
}

# run ARGS...: output in $work/out, status in $rc.
run() {
	BULKTEST=$work/client VMSTAT=$work/vmstat SYSCTL=$work/sysctl \
	    SLEEP=$work/sleep sh "$script" "$@" >"$work/out" 2>&1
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
