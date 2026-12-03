# Stubs and helpers of tests/boot-check-test.sh.  Source it with $work (a
# scratch directory) and $script (tools/boot-check.sh) set and the counters
# total and passed initialised; it only defines functions and writes the
# stub commands into $work.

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
