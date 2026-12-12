#!/bin/sh
# Copies the FreeBSD sources the modules need out of SYSDIR and applies
# the patches of this repository to the copy; SYSDIR itself is never
# changed.  The copy is rebuilt only when SYSDIR or a patch changes, so
# that make does not recompile everything on every run.
#
#   prepare-src.sh SYSDIR PATCHDIR OUTDIR
#
# OUTDIR receives sys/contrib/vchiq and the audio driver files of
# sys/arm/broadcom/bcm2835.
#
# The patches are written against FreeBSD 15.1.  PATCHDIR/compat/*.patch
# bring a newer tree back to that form where it differs: each is applied
# first, and only to a tree it applies to; a tree without the change is
# left as it is.

set -eu

usage() {
	echo "usage: prepare-src.sh SYSDIR PATCHDIR OUTDIR" >&2
	exit 64
}

[ $# -eq 3 ] || usage
sysdir=$1
patchdir=$2
outdir=$3

files="contrib/vchiq arm/broadcom/bcm2835/bcm2835_audio.c arm/broadcom/bcm2835/vc_vchi_audioserv_defs.h"

for f in $files; do
	if [ ! -e "$sysdir/$f" ]; then
		echo "prepare-src: $sysdir/$f not found; set SYSDIR to a FreeBSD sys/ tree" >&2
		exit 66
	fi
done

# The stamp covers the tree path, the content of the copied files, this
# script and every patch.
stamp=$( {
	echo "$sysdir"
	(cd "$sysdir" && find $files -type f | sort | xargs cksum)
	cat "$0" "$patchdir"/*.patch "$patchdir"/compat/*.patch 2>/dev/null || true
} | cksum)
if [ -f "$outdir/.stamp" ] && [ "$(cat "$outdir/.stamp")" = "$stamp" ]; then
	exit 0
fi

rm -rf "$outdir"
mkdir -p "$outdir/sys"
(cd "$sysdir" && tar -cf - $files) | (cd "$outdir/sys" && tar -xf -)

for p in "$patchdir"/compat/*.patch; do
	[ -e "$p" ] || continue
	if patch -s -f -p1 --dry-run -d "$outdir" < "$p" > /dev/null 2>&1; then
		patch -s -f -p1 -d "$outdir" < "$p"
		echo "prepare-src: $(basename "$p") applied (newer tree)"
	fi
done

for p in "$patchdir"/*.patch; do
	[ -e "$p" ] || continue
	if ! patch -s -f -p1 -d "$outdir" < "$p"; then
		echo "prepare-src: $p does not apply to $sysdir" >&2
		rm -rf "$outdir"
		exit 65
	fi
done

echo "$stamp" > "$outdir/.stamp"
echo "prepare-src: sources in $outdir"
