# Memory snapshot helpers for the board tests.  Source this file; it only
# defines functions and one default, and does nothing on load.
#
#   . "$here/memsnap.sh"
#   memSnapshot FILE [PATTERN]
#   memCompare BEFORE AFTER THRESHOLD DONE TOTAL
#   memWired
#
#
# memWired prints the wired page count of "vmstat -s" and returns 1 when
# vmstat fails or prints no wired line.
#
# memSnapshot reads the wired count last: the first "vmstat -m" after boot
# itself wires about 110 pages for good [M] (Zero 2 W, 15.1), so a count
# read before it made the first snapshot after boot too low, and the next
# one showed that growth as the test's.
#
# memSnapshot writes one record per line, "KIND NAME INUSE BYTES":
#   wired pages N 0       from "vmstat -s", the line with "pages wired"
#   malloc NAME N BYTES   from "vmstat -m", rows whose type name matches
#   zone NAME N BYTES     from "vmstat -z", rows whose zone name matches
# PATTERN is an extended regular expression matched case-insensitively
# against the name (spaces in names become "_").  Default: vchi (the malloc
# type is "VCHI" [M], which "vchiq" does not match; "vchiq_up" and the like
# are matched too), vcpagelist, bcm2835, sound, pcm, busdma, bounce.  Returns 1 if a vmstat call fails or prints no
# wired line.  VMSTAT replaces the command, e.g. by a stub.
#
# Formats; -m is [M] on a Zero 2 W (FreeBSD 15.1 GENERIC arm64), -s and -z
# are [R] from vmstat(8) and usr.bin/vmstat/vmstat.c in the FreeBSD tree:
#   -s  "<count> pages wired down" (matched on "pages wired")
#   -m  "<type> <Use> <Memory> <Req> <Size(s)>" with Memory in bytes and no
#       K, e.g. "VCHI 7 3968 499 64,256,512,1024" [M] on 15.1; the older
#       format "<Memory>K" (kilobytes) is accepted too.  The type may hold
#       spaces; Use is the first number followed by two more numbers
#       (Memory with an optional K, Req).  The bytes column of a snapshot is
#       Memory in bytes either way.
#   -z  "<zone>: <size>, <limit>, <used>, <free>, <req>, <fail>, ..."
#
# memCompare prints a before/after/delta table and a verdict line.  It
# returns 1 (leak) when an in-use count of any type or zone grew, or wired
# pages grew by more than THRESHOLD.  A name missing from AFTER counts as 0
# ("gone"), one missing from BEFORE as 0 ("new").  DONE of TOTAL cycles is
# only reported; TOTAL must be at least 1 (growth is divided by it).

memDefaultPattern='vchi|vcpagelist|bcm2835|sound|pcm|busdma|bounce'

memWired() {
	wiredS=$(${VMSTAT:-vmstat} -s 2>/dev/null) || return 1
	printf '%s\n' "$wiredS" | awk '
	    /pages wired/ && $1 ~ /^[0-9]+$/ { print $1; found = 1; exit }
	    END { exit !found }'
}

memSnapshot() {
	snapFile=$1
	snapPattern=${2:-$memDefaultPattern}
	snapCmd=${VMSTAT:-vmstat}
	snapM=$($snapCmd -m 2>/dev/null) || return 1
	snapZ=$($snapCmd -z 2>/dev/null) || return 1
	snapW=$(memWired) || return 1
	echo "wired pages $snapW 0" >"$snapFile"
	printf '%s\n' "$snapM" | awk -v pat="$snapPattern" '
	    { for (i = 2; i < NF; i++)
		if ($i ~ /^[0-9]+$/ && $(i + 1) ~ /^[0-9]+K?$/ && $(i + 2) ~ /^[0-9]+$/) break
	      if (i + 2 > NF) next
	      name = $1
	      for (j = 2; j < i; j++) name = name "_" $j
	      if (tolower(name) !~ pat) next
	      mem = $(i + 1); unit = 1
	      if (mem ~ /K$/) { sub(/K$/, "", mem); unit = 1024 }
	      print "malloc", name, $i, mem * unit }' >>"$snapFile"
	printf '%s\n' "$snapZ" | awk -F: -v pat="$snapPattern" '
	    NF >= 2 { name = $1; gsub(/ /, "_", name)
	      if (tolower(name) !~ pat) next
	      if (split($2, f, ",") < 4) next
	      print "zone", name, f[3] + 0, (f[3] + 0) * (f[1] + 0) }' >>"$snapFile"
}

memCompare() {
	awk -v thr="$3" -v done="$4" -v total="$5" '
	FNR == 1 { file++ }
	{ key = $1 " " $2
	  if (!(key in seen)) { seen[key] = 1; order[++n] = key } }
	file == 1 { bi[key] = $3; bb[key] = $4; next }
	{ ai[key] = $3; ab[key] = $4 }
	END {
	  printf "%-7s %-28s %10s %10s %8s %10s\n", "kind", "name", "before", "after", "delta", "bytes"
	  for (i = 1; i <= n; i++) {
	    key = order[i]; split(key, p, " ")
	    b = (key in bi) ? bi[key] + 0 : 0
	    a = (key in ai) ? ai[key] + 0 : 0
	    d = a - b
	    note = (key in ai) ? ((key in bi) ? "" : " new") : " gone"
	    printf "%-7s %-28s %10d %10d %+8d %+10d%s\n", p[1], p[2], b, a, d, ab[key] - bb[key], note
	    if (p[1] == "wired") wd = d
	    else {
	      typed++
	      if (d > 0) grown = grown sprintf("%s %s +%d in use (%.2f per cycle), ", p[1], p[2], d, d / total)
	    }
	  }
	  if (typed == 0) print "note: no malloc type or zone matched the pattern, only wired pages are judged"
	  wtxt = sprintf("wired %+d pages (limit %d)", wd, thr)
	  if (grown != "" || wd > thr) {
	    print "FAIL leak verdict: " done " of " total " cycles, " grown wtxt
	    exit 1
	  }
	  print "PASS leak verdict: " done " of " total " cycles, no type or zone grew, " wtxt
	}' "$1" "$2"
}
