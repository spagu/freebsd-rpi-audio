#!/bin/sh
# Host tests for tools/prepare-src.sh.  Builds a fake SYSDIR in a temp dir,
# so no FreeBSD tree and no root are needed.  Prints PASS/FAIL per case and
# "N of M passed" at the end; exit status is non-zero if any case failed.
#
#   sh tests/prepare-src-test.sh

set -u

here=$(cd "$(dirname "$0")" && pwd)
script=$here/../tools/prepare-src.sh
work=$(mktemp -d "${TMPDIR:-/tmp}/prepare-src-test.XXXXXX") || exit 1
trap 'rm -rf "$work"' EXIT HUP INT TERM

total=0
passed=0
sysdir=$work/sys
patchdir=$work/patches
outdir=$work/out
audio=arm/broadcom/bcm2835/bcm2835_audio.c

# Fresh fake SYSDIR, empty PATCHDIR, no OUTDIR.
setup() {
	rm -rf "$sysdir" "$patchdir" "$outdir"
	mkdir -p "$sysdir/contrib/vchiq/sub" "$sysdir/arm/broadcom/bcm2835" "$patchdir"
	echo "vchiq one" > "$sysdir/contrib/vchiq/a.c"
	echo "vchiq two" > "$sysdir/contrib/vchiq/sub/b.c"
	printf 'line1\nline2\nline3\n' > "$sysdir/$audio"
	echo "#define X 1" > "$sysdir/arm/broadcom/bcm2835/vc_vchi_audioserv_defs.h"
}

# Writes a patch that turns line2 into LINE2 (extra argument: header note).
write_patch() {
	cat > "$patchdir/$1.patch" <<PEOF
$2
--- a/sys/$audio
+++ b/sys/$audio
@@ -1,3 +1,3 @@
 line1
-line2
+LINE2
 line3
PEOF
}

# run_case NAME: the case function sets up, runs, and returns 0 on success.
run_case() {
	total=$((total + 1))
	if "$1"; then
		passed=$((passed + 1))
		echo "PASS $1"
	else
		echo "FAIL $1"
	fi
}

run() { sh "$script" "$sysdir" "$patchdir" "$outdir" >"$work/log" 2>&1; }

case_wrong_arg_count() {
	setup
	sh "$script" a b >/dev/null 2>"$work/log"; r1=$?
	sh "$script" a b c d >/dev/null 2>&1; r2=$?
	sh "$script" >/dev/null 2>&1; r3=$?
	[ $r1 -eq 64 ] && [ $r2 -eq 64 ] && [ $r3 -eq 64 ] && grep -q usage "$work/log"
}

case_missing_file() {
	setup
	rm "$sysdir/arm/broadcom/bcm2835/vc_vchi_audioserv_defs.h"
	run; r=$?
	[ $r -eq 66 ] && grep -q "vc_vchi_audioserv_defs.h not found" "$work/log" && [ ! -e "$outdir" ]
}

case_missing_vchiq_dir() {
	setup
	rm -rf "$sysdir/contrib/vchiq"
	run; r=$?
	[ $r -eq 66 ] && grep -q "contrib/vchiq not found" "$work/log"
}

case_no_patches_plain_copy() {
	setup
	run || return 1
	diff -r "$sysdir/contrib/vchiq" "$outdir/sys/contrib/vchiq" >/dev/null &&
		cmp -s "$sysdir/$audio" "$outdir/sys/$audio" &&
		cmp -s "$sysdir/arm/broadcom/bcm2835/vc_vchi_audioserv_defs.h" \
			"$outdir/sys/arm/broadcom/bcm2835/vc_vchi_audioserv_defs.h" &&
		[ -f "$outdir/.stamp" ]
}

case_patch_applies() {
	setup
	write_patch one ""
	before=$(cksum < "$sysdir/$audio")
	run || return 1
	grep -q LINE2 "$outdir/sys/$audio" &&
		[ "$(cksum < "$sysdir/$audio")" = "$before" ] &&
		! grep -q LINE2 "$sysdir/$audio"
}

case_patch_fails() {
	setup
	write_patch one ""
	printf 'other\ncontent\nhere\n' > "$sysdir/$audio"
	run; r=$?
	[ $r -eq 65 ] && [ ! -e "$outdir" ] && grep -q "does not apply" "$work/log"
}

case_second_run_no_recopy() {
	setup
	write_patch one ""
	run || return 1
	echo keep > "$outdir/sys/marker"
	run || return 1
	[ -f "$outdir/sys/marker" ] && ! grep -q "sources in" "$work/log"
}

case_patch_change_recopies() {
	setup
	write_patch one ""
	run || return 1
	echo keep > "$outdir/sys/marker"
	write_patch one "changed header note"
	run || return 1
	[ ! -e "$outdir/sys/marker" ] && grep -q LINE2 "$outdir/sys/$audio"
}

case_patch_added_recopies() {
	setup
	run || return 1
	echo keep > "$outdir/sys/marker"
	write_patch one ""
	run || return 1
	[ ! -e "$outdir/sys/marker" ] && grep -q LINE2 "$outdir/sys/$audio"
}

case_patch_removed_recopies() {
	setup
	write_patch one ""
	run || return 1
	rm "$patchdir/one.patch"
	run || return 1
	! grep -q LINE2 "$outdir/sys/$audio"
}

# The header of prepare-src.sh says the copy is rebuilt when SYSDIR changes;
# the stamp only hashes the SYSDIR path, not its content.
case_sysdir_content_change_recopies() {
	setup
	run || return 1
	echo keep > "$outdir/sys/marker"
	echo "vchiq changed" > "$sysdir/contrib/vchiq/a.c"
	run || return 1
	[ ! -e "$outdir/sys/marker" ] && grep -q changed "$outdir/sys/contrib/vchiq/a.c"
}

# A compat patch that turns "newer" back into line2, for a newer tree.
write_compat() {
	mkdir -p "$patchdir/compat"
	cat > "$patchdir/compat/c.patch" <<PEOF
--- a/sys/$audio
+++ b/sys/$audio
@@ -1,3 +1,3 @@
 line1
-newer
+line2
 line3
PEOF
}

# Newer tree: the compat patch applies first, then the series does.
case_compat_newer_tree() {
	setup
	write_patch one ""
	write_compat
	printf 'line1\nnewer\nline3\n' > "$sysdir/$audio"
	run || return 1
	grep -q LINE2 "$outdir/sys/$audio" && grep -q "c.patch applied" "$work/log" &&
		grep -q newer "$sysdir/$audio"
}

# Tree the series is written against: the compat patch is skipped.
case_compat_skipped_on_base_tree() {
	setup
	write_patch one ""
	write_compat
	run || return 1
	grep -q LINE2 "$outdir/sys/$audio" && ! grep -q "c.patch applied" "$work/log" &&
		[ -z "$(find "$outdir" -name '*.rej' -o -name '*.orig')" ]
}

case_compat_change_recopies() {
	setup
	run || return 1
	echo keep > "$outdir/sys/marker"
	write_compat
	run || return 1
	[ ! -e "$outdir/sys/marker" ]
}

for c in case_wrong_arg_count case_missing_file case_missing_vchiq_dir \
	case_no_patches_plain_copy case_patch_applies case_patch_fails \
	case_second_run_no_recopy case_patch_change_recopies \
	case_patch_added_recopies case_patch_removed_recopies \
	case_sysdir_content_change_recopies case_compat_newer_tree \
	case_compat_skipped_on_base_tree case_compat_change_recopies; do
	run_case "$c"
done

echo "$passed of $total passed"
[ "$passed" -eq "$total" ]
