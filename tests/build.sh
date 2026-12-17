#!/bin/bash
# Exercise port.mk entirely offline, including retries in the same output directory.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
top=$PWD
mkdir -p build/tests
work=$(mktemp -d "$top/build/tests/port.XXXXXX")
trap 'echo "FAILED  port builds (see $work)" >&2' ERR
cd "$work"
mkdir pkg
echo first >pkg/input.c
tar -czf pkg.tgz pkg
sum=$(shasum -a 256 pkg.tgz | cut -d' ' -f1)
cat >Makefile <<'EOF'
NAME = fixture
BUILD = cp input.c program
BINARY = program
include $(KIT)/port.mk
EOF
build() {
	local bin=fixture
	for arg in "$@"; do if [ "$arg" = PATCHED=1 ]; then bin=fixture-patched; fi; done
	make -s KIT="$top" OUT="$work/out" CACHE="$work/cache" "$@" "$work/out/$bin.elf" >>log 2>&1
}
fetch() { build URL="file://$work/pkg.tgz" SHA256="$sum" "$@"; }
reject() {
	for round in 1 2; do
		if fetch "$@"; then echo "accepted bad input on attempt $round" >&2; exit 1; fi
	done
}
reject SHA256=0000000000000000000000000000000000000000000000000000000000000000
echo broken >change.patch
reject PATCHED=1 PATCHES=change.patch
cat >change.patch <<'EOF'
--- a/input.c
+++ b/input.c
@@ -1 +1 @@
-first
+second
EOF
fetch PATCHED=1 PATCHES=change.patch
grep -qx second out/fixture-patched.elf
sed 's/second/third/' change.patch >next.patch
mv next.patch change.patch
fetch PATCHED=1 PATCHES=change.patch
grep -qx third out/fixture-patched.elf
fetch
grep -qx first out/fixture.elf
echo local >input.c
build
grep -qx local out/fixture.elf
echo edited >input.c
build
grep -qx edited out/fixture.elf
# Use an existing local commit so the fixture never needs credentials or a network.
if [ -d "$top/.git" ] || [ -f "$top/.git" ]; then
	rev=$(git -C "$top" rev-parse HEAD)
	build GIT="$top" REV="$rev" BUILD="cp README.md program"
	git -C "$top" show HEAD:README.md | cmp - out/fixture.elf
	for round in 1 2; do
		if build GIT="$top" REV=missing-revision BUILD="cp README.md program"; then
			echo "reused a stale revision" >&2
			exit 1
		fi
	done
	build GIT="$top" REV="$rev" BUILD="cp README.md program"
	echo "ok      revision changes and failed fetch retries"
fi
echo "ok      checksums, patch retries, local sources and switching builds"

# Exercise the final link too. The system make can see identical timestamps
# for several different programs built in quick succession.
mkdir rapid
cd rapid
cat >Makefile <<'EOF'
NAME = local
BUILD = jam-cc -O2 program.c -o program
BINARY = program
include $(KIT)/port.mk
EOF
for code in 0 3 4 5; do
	echo "int main(void) { return $code; }" >program.c
	make -s KIT="$top" OUT="$PWD/out" all "$PWD/out/local.debug.corevm" >>../log 2>&1
	for program in out/local.corevm out/local.debug.corevm; do
		got=0
		"$top/sysroot/bin/jam-run" "$program" local >>../log 2>&1 || got=$?
		test "$got" = "$code"
	done
done
echo "ok      rapid local edits relink release and debug programs"
