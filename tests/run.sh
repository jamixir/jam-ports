#!/bin/bash
# Runs the tests in the PVM. What they print must be what tests/NAME.txt says or, without that file, what
# the same program prints on this machine. Usage: tests/run.sh [NAME...]
set -uo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/sysroot/bin:$PATH"
mkdir -p build/tests
work="$(mktemp -d "$PWD/build/tests/run.XXXXXX")"
failed=0
requested=$#

result() {
	if [ "$1" = 0 ]; then echo "ok      $2"; else echo "FAILED  $2: see $work/$name"; failed=1; fi
}

[ $# -gt 0 ] || set -- $(cd tests && ls *.c *.cpp | sed 's/\..*//')
for name in "$@"; do
	out="$work/$name" file="tests/$name.c" here=cc there=jam-cc input=/dev/null
	if [ ! -f "$file" ]; then file="tests/$name.cpp" here="c++ -std=c++20" there="jam-c++ -std=c++20"; fi
	[ -f "tests/$name.in" ] && input="tests/$name.in"

	# Each program starts in a directory with a.txt and d/
	mkdir -p "$out/pc/d" "$out/vm/d"
	printf 'file A\n' | tee "$out/pc/a.txt" >"$out/vm/a.txt"
	if [ -f "tests/$name.txt" ]; then
		cp "tests/$name.txt" "$out/expected"
	else
		$here -O1 -w -fno-builtin "$file" -pthread -lm -o "$out/here" && (cd "$out/pc" && ../here >../expected)
		result $? "$name on this machine"
	fi
	[ "$name" = float ] && continue  # it compares our arithmetic with this machine's

	for options in "-O2" "-O2 -flto"; do
		$there $options -w "$file" -o "$out/elf" && jam-link -g "$out/elf" -o "$out/corevm" &&
			jam-run --root "$out/vm" "$out/corevm" "$name" <"$input" >"$out/got" 2>"$out/log" && diff "$out/expected" "$out/got" >"$out/diff"
		result $? "$name $options"
	done
done
if [ "$requested" = 0 ]; then
	tests/regressions.sh || failed=1
	tests/build.sh || failed=1
	tests/pvm.sh || failed=1
	tests/security.sh || failed=1
fi
exit $failed
