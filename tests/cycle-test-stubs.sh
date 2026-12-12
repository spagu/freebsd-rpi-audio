# Stubs and helpers of tests/cycle-test-test.sh.  Source it with $work (a
# scratch directory) and $script (tools/cycle-test.sh) set and the counters
# total and passed initialised; it only defines functions and writes the
# stub commands into $work.

# Module state lives in $STUB_DIR: loaded.NAME marks a loaded module,
# refuse.NAME makes every unload fail, busy.NAME makes the next one fail.
cat > "$work/kldload" <<'EOF'
#!/bin/sh
w=$STUB_DIR
echo "$*" >> "$w/loads"
[ -f "$w/loadfail" ] && exit 1
m=${1##*/}
touch "$w/loaded.${m%.ko}"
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
{ [ -f "$STUB_DIR/loaded.bcm2835_audio" ] ||
    [ -f "$STUB_DIR/loaded.bcm2835_pwmaudio" ]; } && [ ! -f "$STUB_DIR/nopcm" ]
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
# vmstat -s, -m (Memory in bytes, as on 15.1) and -z in the formats of vmstat(8).  vmstat.fail.X fails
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
	echo "         Type Use Memory Req Size(s)"
	if [ ! -f "$w/drop.m" ] || [ "$n" -eq 0 ]; then
		echo "        vchiq     10   2048       30  16,32"
	fi
	echo "     pcm buf $((5 + $(v gm)))   1024       30  64"
	echo "       devbuf    900 102400     5000  16,32,64"
	echo "      vchiq_x      0      0        0"
	echo "         VCHI      7   3968      499  64,256,512,1024"
	echo "   vcpagelist      0      0        0"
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

