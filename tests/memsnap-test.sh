#!/bin/sh
# Host tests for tools/memsnap.sh.  vmstat is a stub that prints fixtures in
# the formats of vmstat(8); the cases for the Memory column are in
# memsnap-test-formats.sh, those of memWired in memsnap-test-wired.sh.  Prints PASS/FAIL
# per case and "N of M passed"; exit status is non-zero if any case failed.
#
#   sh tests/memsnap-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
helper=$here/../tools/memsnap.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/memsnap-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0

# Every call is logged to $FIX/calls (the order of a snapshot's reads).
cat > "$work/vmstat" <<'EOF'
#!/bin/sh
echo "$1" >> "$FIX/calls"
[ -f "$FIX/fail.$1" ] && exit 1
cat "$FIX/vmstat$1"
EOF
chmod +x "$work/vmstat"

FIX=$work/fix
export FIX
VMSTAT=$work/vmstat
export VMSTAT

# fixtures: wired line plus noise; names with spaces; a zone without sizes.
fixtures() {
	rm -rf "$FIX"
	mkdir -p "$FIX"
	printf '%s\n' '     2048 pages active' '    12345 pages wired down' > "$FIX/vmstat-s"
	printf '%s\n' \
	    '         Type InUse MemUse Requests  Size(s)' \
	    '        vchiq    10     2K       30  16,32' \
	    '     sound buf     3     4K        9  64' \
	    '       devbuf   900   100K     5000  16,32,64' \
	    '      VCHIQ_up     0     0K        0' \
	    'junk line' > "$FIX/vmstat-m"
	printf '%s\n' \
	    'ITEM                   SIZE  LIMIT     USED     FREE      REQ     FAIL SLEEP XDOMAIN' \
	    'UMA Kegs:               384,      0,     100,       5,     200,      0,     0,      0' \
	    'busdma bounce:         4096,      0,       2,       1,      10,      0,     0,      0' \
	    'pcm short:               12' > "$FIX/vmstat-z"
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

# snap FILE VALUES...: writes a snapshot file from lines given as arguments.
snap() {
	f=$1
	shift
	printf '%s\n' "$@" > "$f"
}

# compare BEFORE AFTER THRESHOLD: runs memCompare in a subshell.
compare() {
	( . "$helper"; memCompare "$work/$1" "$work/$2" "$3" 4 5 ) > "$work/out"
}

case_source_is_silent() {
	out=$( . "$helper" ) && [ -z "$out" ]
}

case_snapshot_content() {
	fixtures
	( . "$helper"; memSnapshot "$work/s" ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc vchiq 10 2048
malloc sound_buf 3 4096
malloc VCHIQ_up 0 0
zone busdma_bounce 2 8192" ]
}

case_snapshot_pattern() {
	fixtures
	( . "$helper"; memSnapshot "$work/s" '^devbuf$|kegs' ) || return 1
	[ "$(cat "$work/s")" = "wired pages 12345 0
malloc devbuf 900 102400
zone UMA_Kegs 100 38400" ]
}

case_snapshot_vmstat_fails() {
	for call in -s -m -z; do
		fixtures
		touch "$FIX/fail.$call"
		( . "$helper"; memSnapshot "$work/s" ) && return 1
	done
	return 0
}

case_snapshot_no_wired_line() {
	fixtures
	echo '     2048 pages active' > "$FIX/vmstat-s"
	( . "$helper"; memSnapshot "$work/s" ) && return 1
	echo 'x pages wired down' > "$FIX/vmstat-s"
	( . "$helper"; memSnapshot "$work/s" ) && return 1
	return 0
}

case_compare_equal() {
	snap "$work/b" 'wired pages 100 0' 'malloc a 5 50' 'zone z 2 20'
	compare b b 0
	[ $? -eq 0 ] &&
		grep -q "^PASS leak verdict: 4 of 5 cycles, no type or zone grew, wired +0 pages (limit 0)$" "$work/out" &&
		grep -q "^kind  *name  *before  *after  *delta  *bytes$" "$work/out"
}

case_compare_growth_per_cycle() {
	snap "$work/b" 'wired pages 100 0' 'malloc a 5 50' 'zone z 2 20'
	snap "$work/a" 'wired pages 100 0' 'malloc a 7 90' 'zone z 2 20'
	compare b a 64
	[ $? -eq 1 ] &&
		grep -q "^malloc  *a  *5  *7  *+2  *+40$" "$work/out" &&
		grep -q "^FAIL leak verdict: 4 of 5 cycles, malloc a +2 in use (0.40 per cycle), wired" "$work/out"
}

case_compare_two_growing() {
	snap "$work/b" 'wired pages 100 0' 'malloc a 5 50' 'zone z 2 20'
	snap "$work/a" 'wired pages 100 0' 'malloc a 6 50' 'zone z 4 20'
	compare b a 64
	[ $? -eq 1 ] &&
		grep -q "malloc a +1 in use (0.20 per cycle), zone z +2 in use (0.40 per cycle), wired" "$work/out"
}

case_compare_wired_threshold() {
	snap "$work/b" 'wired pages 100 0'
	snap "$work/a" 'wired pages 164 0'
	compare b a 64
	[ $? -eq 0 ] || return 1
	snap "$work/a" 'wired pages 165 0'
	compare b a 64
	[ $? -eq 1 ] &&
		grep -q "^FAIL leak verdict: 4 of 5 cycles, wired +65 pages (limit 64)$" "$work/out" &&
		grep -q "^note: no malloc type or zone matched" "$work/out"
}

case_compare_shrink_is_fine() {
	snap "$work/b" 'wired pages 100 0' 'malloc a 5 50'
	snap "$work/a" 'wired pages 90 0' 'malloc a 3 30'
	compare b a 0
	[ $? -eq 0 ] && grep -q "^malloc  *a  *5  *3  *-2  *-20$" "$work/out"
}

case_compare_gone_and_new() {
	snap "$work/b" 'wired pages 100 0' 'malloc old 5 50'
	snap "$work/a" 'wired pages 100 0' 'malloc fresh 0 0'
	compare b a 0
	[ $? -eq 0 ] &&
		grep -q "^malloc  *old  *5  *0  *-5  *-50 gone$" "$work/out" &&
		grep -q "^malloc  *fresh  *0  *0  *+0  *+0 new$" "$work/out" || return 1
	snap "$work/a" 'wired pages 100 0' 'malloc fresh 2 20'
	compare b a 0
	[ $? -eq 1 ] && grep -q "malloc fresh +2 in use" "$work/out"
}

. "$here/memsnap-test-formats.sh"
. "$here/memsnap-test-wired.sh"

for c in case_source_is_silent case_snapshot_content case_snapshot_pattern \
    case_wired_count case_wired_fails case_snapshot_wired_last \
    case_snapshot_vmstat_fails case_snapshot_no_wired_line \
    case_compare_equal case_compare_growth_per_cycle case_compare_two_growing \
    case_compare_wired_threshold case_compare_shrink_is_fine \
    case_compare_gone_and_new case_snapshot_bytes_format case_snapshot_default_pattern \
    case_snapshot_bytes_header_ignored case_snapshot_k_format_still_accepted \
    case_snapshot_mixed_formats case_snapshot_row_without_requests_skipped; do
	run_case "$c"
done

echo "$passed of $total passed"
[ $passed -eq $total ]
