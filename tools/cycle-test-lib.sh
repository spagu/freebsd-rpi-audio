# Steps and helpers of cycle-test.sh: counting, module state, the reload and
# playing cycles and the leak run.  Source this file after the variables of
# cycle-test.sh (kldload, kldunload, kldstat, sysctl, sndstat, sleep, melody,
# playtest, module, audio, unit, output, seconds, warmup, threshold, pattern, count,
# here) are set; it only defines functions and the counters, and runs nothing.

total=0
passed=0

# step NAME COMMAND...: runs COMMAND, counts it, prints PASS or FAIL.
step() {
	name=$1
	shift
	total=$((total + 1))
	if "$@"; then
		passed=$((passed + 1))
		echo "PASS $name"
		return 0
	fi
	echo "FAIL $name"
	return 1
}

# fails COMMAND...: succeeds when COMMAND fails.
fails() {
	! "$@" >/dev/null 2>&1
}

loaded() {
	$kldstat -q -n "$1" >/dev/null 2>&1
}

# waitPcm: waits up to 10 s for dev.pcm.<unit> to answer.
waitPcm() {
	tries=0
	while [ $tries -lt 20 ]; do
		$sysctl -n "dev.pcm.$unit.callbacks" >/dev/null 2>&1 && return 0
		$sleep 0.5
		tries=$((tries + 1))
	done
	return 1
}

# onePcm: /dev/sndstat lists exactly one pcm device.
onePcm() {
	[ "$(grep -c '^pcm[0-9]' "$sndstat" 2>/dev/null)" = 1 ]
}

play() {
	if [ -n "$output" ]; then
		sh "$playtest" -u "$unit" -o "$output" -s "$seconds"
	else
		sh "$playtest" -u "$unit" -s "$seconds"
	fi
}

# reload: loads the audio module, waits for its pcm unit and plays.
reload() {
	$kldload "$audio" && waitPcm && onePcm && play
}

# cycle: one unload and load with a tone at the end.
cycle() {
	$kldunload "$module" && ! loaded "$module" && reload
}

# playingCycle: unloads while a tone plays, then loads and plays again.
playingCycle() {
	$melody -d /dev/dsp tone 440 10 >/dev/null 2>&1 &
	player=$!
	$sleep 2
	if $kldunload "$module"; then
		echo "unload during playback: done"
	else
		echo "unload during playback: refused, retried after the player"
		wait $player
		$kldunload "$module" || return 1
	fi
	wait $player
	echo "player exit status $?"
	! loaded "$module" && reload
}

# runCycles NAME COMMAND N: N steps "NAME i" running COMMAND; cyclesOk
# counts the ones that passed.
runCycles() {
	cyclesOk=0
	i=1
	while [ $i -le "$3" ]; do
		step "$1 $i" "$2" && cyclesOk=$((cyclesOk + 1))
		i=$((i + 1))
	done
}

# leakRun: warm-up, snapshot, "count" cycles, snapshot, verdict (a step).
leakRun() {
	. "$here/memsnap.sh"
	snapDir=$(mktemp -d "${TMPDIR:-/tmp}/cycle-test.XXXXXX") || exit 1
	trap 'rm -rf "$snapDir"' EXIT HUP INT TERM
	if [ "$module" = bcm2835_audio ]; then
		step "vchiq loaded" loaded vchiq || return 1
	fi
	loaded "$module" || step "initial load" reload
	runCycles warm-up cycle "$warmup"
	step "snapshot before" memSnapshot "$snapDir/before" "$pattern" || return 1
	runCycles cycle cycle "$count"
	step "snapshot after" memSnapshot "$snapDir/after" "$pattern" || return 1
	step "leak verdict" memCompare "$snapDir/before" "$snapDir/after" \
	    "$threshold" "$cyclesOk" "$count"
}

