# Cases of tests/memsnap-test.sh for the two formats of the Memory column of
# "vmstat -m": bytes without a suffix (FreeBSD 15.1 arm64 [M]) and the older
# one with a K suffix.  Source it after memsnap-test.sh defined fixtures and
# run_case.

# fixtureBytes: the lines "vmstat -m" prints on 15.1, taken from a board.
fixtureBytes() {
	fixtures
	printf '%s\n' \
	    '         Type Use Memory Req Size(s)' \
	    '         VCHI   7   3968 499 64,256,512,1024' \
	    '     sound buf   3   4096   9 64' \
	    '       devbuf 900 102400 5000 16,32,64' \
	    '     VCHIQ_up   0      0   0' > "$FIX/vmstat-m"
}

case_snapshot_bytes_format() {
	fixtureBytes
	( . "$helper"; memSnapshot "$work/s" 'vchi|sound' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc VCHI 7 3968
malloc sound_buf 3 4096
malloc VCHIQ_up 0 0" ]
}

case_snapshot_default_pattern() {
	fixtureBytes
	printf '%s\n' '   vcpagelist   2   2048  4 64' >> "$FIX/vmstat-m"
	( . "$helper"; memSnapshot "$work/s" ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc VCHI 7 3968
malloc sound_buf 3 4096
malloc VCHIQ_up 0 0
malloc vcpagelist 2 2048
zone busdma_bounce 2 8192" ]
}

case_snapshot_bytes_header_ignored() {
	fixtureBytes
	( . "$helper"; memSnapshot "$work/s" 'type|memory|req' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0" ]
}

case_snapshot_k_format_still_accepted() {
	fixtures
	( . "$helper"; memSnapshot "$work/s" 'vchiq$|sound' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc vchiq 10 2048
malloc sound_buf 3 4096" ]
}

case_snapshot_mixed_formats() {
	fixtures
	printf '%s\n' \
	    '         Type Use Memory Req Size(s)' \
	    '       vchiq 10 2048 30 16,32' \
	    '     sound buf 3 4K 9 64' > "$FIX/vmstat-m"
	( . "$helper"; memSnapshot "$work/s" 'vchiq|sound' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc vchiq 10 2048
malloc sound_buf 3 4096" ]
}

case_snapshot_row_without_requests_skipped() {
	fixtures
	printf '%s\n' '       vchiq 10 2048' > "$FIX/vmstat-m"
	( . "$helper"; memSnapshot "$work/s" 'vchiq|sound' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0" ]
}
