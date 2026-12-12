# Cases of tests/memsnap-test.sh for memWired and the order of the reads of
# memSnapshot.  Source it after memsnap-test.sh defined fixtures and
# run_case; the vmstat stub logs each call to $FIX/calls.

case_wired_count() {
	fixtures
	[ "$( . "$helper"; memWired )" = 12345 ]
}

case_wired_fails() {
	fixtures
	touch "$FIX/fail.-s"
	( . "$helper"; memWired ) && return 1
	fixtures
	echo '     2048 pages active' > "$FIX/vmstat-s"
	( . "$helper"; memWired ) && return 1
	return 0
}

# The wired count is read after -m and -z, so what their first call after
# boot wires is in the same snapshot.
case_snapshot_wired_last() {
	fixtures
	( . "$helper"; memSnapshot "$work/s" ) || return 1
	[ "$(tr '\n' ' ' < "$FIX/calls")" = "-m -z -s " ]
}
