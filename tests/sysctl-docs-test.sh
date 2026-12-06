#!/bin/sh
# Host test: the hw.vchiq.* sysctls the patches add and the ones man/vchiq.4
# describes are the same set, and every one that is also a loader tunable
# (CTLFLAG_RWTUN or CTLFLAG_RDTUN) is named in the LOADER TUNABLES section.
# Needs no FreeBSD tree.  Prints PASS/FAIL per check and "N of M passed";
# the exit status is non-zero if a check failed or no sysctl was found.
#
#   sh tests/sysctl-docs-test.sh
#
# Environment: PATCHDIR and MANPAGE replace the inputs (used by the
# self-check at the end, which feeds the test a page with a name missing).

set -u

here=$(cd "$(dirname "$0")" && pwd)
patchDir=${PATCHDIR:-$here/../patches}
manPage=${MANPAGE:-$here/../man/vchiq.4}

total=0
passed=0

check() {
	total=$((total + 1))
	if [ "$2" -eq 0 ]; then
		passed=$((passed + 1))
		echo "PASS $1"
	else
		echo "FAIL $1"
	fi
}

# Names declared in the patches: "name flags" per line.  A declaration is
# an added line "+SYSCTL_<TYPE>(_hw_vchiq, OID_AUTO, name, CTLFLAG_..."
patchSysctls() {
	cat "$patchDir"/*.patch | sed -n \
	    's/^+SYSCTL_[A-Z]*(_hw_vchiq, OID_AUTO, \([a-z_]*\), \(CTLFLAG_[A-Z]*\).*/\1 \2/p'
}

# Names the manual page lists with ".It Va hw.vchiq.name".
manSysctls() {
	sed -n 's/^\.It Va hw\.vchiq\.\([a-z_]*\)$/\1/p' "$manPage"
}

# The text of the LOADER TUNABLES section.
manTunables() {
	sed -n '/^\.Sh LOADER TUNABLES/,/^\.Sh FILES/p' "$manPage"
}

declared=$(patchSysctls)
check "the patches declare a hw.vchiq sysctl" "$([ -n "$declared" ]; echo $?)"

echo "$declared" | while read -r name flags; do
	[ -n "$name" ] || continue
	manSysctls | grep -qx "$name"
	echo "described:$name $?"
	case $flags in
	*TUN)
		manTunables | grep -q "^\.Va hw\.vchiq\.$name"
		echo "tunable:$name $?"
		;;
	esac
done > "${TMPDIR:-/tmp}/sysctl-docs-test.$$"
for name in $(manSysctls); do
	echo "$declared" | grep -q "^$name "
	echo "declared:$name $?"
done >> "${TMPDIR:-/tmp}/sysctl-docs-test.$$"
while read -r what rc; do
	check "$what" "$rc"
done < "${TMPDIR:-/tmp}/sysctl-docs-test.$$"
rm -f "${TMPDIR:-/tmp}/sysctl-docs-test.$$"

# Self-check, once: a page without one of the names must fail the test.
if [ -z "${SYSCTL_DOCS_SELF:-}" ]; then
	first=$(echo "$declared" | sed -n '1s/ .*//p')
	cut=$(mktemp "${TMPDIR:-/tmp}/sysctl-docs-man.XXXXXX") || exit 1
	grep -v "^\.It Va hw\.vchiq\.$first\$" "$manPage" > "$cut"
	SYSCTL_DOCS_SELF=1 MANPAGE=$cut PATCHDIR=$patchDir sh "$0" >/dev/null 2>&1
	check "a page without hw.vchiq.$first fails" "$([ $? -ne 0 ]; echo $?)"
	rm -f "$cut"
fi

echo "$passed of $total passed"
[ "$passed" -eq "$total" ]
