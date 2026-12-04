# Cases of tests/bulk-test-script-test.sh for the busdma zone that is read:
# the zone whose lowaddr is the limit of the bulk data tag, which is
# hw.vchiq.bulk_lowaddr (the stub $STUB_DIR/lowaddr, in decimal as sysctl
# prints it; 836763647 is 0x31dfffff) or 0x3fffffff without it.

# Lowered limit: the zone 0x31dfffff is read, not the 0x3fffffff one.
case_tunable_selects_zone() {
	setup
	touch "$STUB_DIR/zone2"
	echo 836763647 > "$STUB_DIR/lowaddr"
	echo 107 > "$STUB_DIR/bounced2.after"
	echo 999 > "$STUB_DIR/bounced.after"
	run run
	grep -q "^bounce pages used in the zone with lowaddr 0x31dfffff: 7$" "$work/out"
}

case_tunable_pool_line() {
	setup
	touch "$STUB_DIR/zone2"
	echo 836763647 > "$STUB_DIR/lowaddr"
	echo 4000 > "$STUB_DIR/bpages2.before"
	run run
	grep -q "^bounce pool pages of the zone with lowaddr 0x31dfffff: 4000 before, 4096 after$" "$work/out"
}

# The tunable is set but busdma made no such zone: 0, as without a zone.
case_tunable_zone_absent() {
	setup
	echo 836763647 > "$STUB_DIR/lowaddr"
	run run
	[ $rc -eq 0 ] &&
		grep -q "^bounce pages used in the zone with lowaddr 0x31dfffff: 0$" "$work/out"
}

# The default value of the tunable keeps the 1 GiB zone and its wording.
case_tunable_default_value() {
	setup
	touch "$STUB_DIR/zone2"
	echo 1073741823 > "$STUB_DIR/lowaddr"
	echo 70 > "$STUB_DIR/bounced.after"
	run run
	grep -q "^bounce pages used in the 1 GiB zone: 60$" "$work/out"
}

# No tunable readable (module without it): the 1 GiB zone.
case_tunable_unreadable() {
	setup
	touch "$STUB_DIR/zone2"
	echo 70 > "$STUB_DIR/bounced.after"
	run run
	grep -q "^bounce pages used in the 1 GiB zone: 60$" "$work/out"
}
