#!/bin/bash
# A program, a port or a path that somebody else chose must not harm this machine.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/sysroot/bin:$PATH"
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/security.XXXXXX")
name=build
trap 'echo "FAILED  security: $name (see $work)" >&2' ERR
mkdir -p "$work/root" "$work/out"
echo secret >"$work/secret"
echo hello >"$work/root/a.txt"
jam-cc -O2 -w tests/security/hostile.c -o "$work/hostile.elf"
jam-link "$work/hostile.elf" -o "$work/hostile.corevm"

# It has to stop with a message and the status 1, which is not that of a crash
refuse() {
	name=$1
	local expected=$2 status=0
	shift 2
	jam-run --gas 2e9 "$@" "$work/hostile.corevm" hostile "$name" >"$work/$name.out" 2>"$work/$name.log" </dev/null || status=$?
	test "$status" = 1
	grep -qF -- "$expected" "$work/$name.log"
	if grep -q 'the end' "$work/$name.out"; then false; fi
}
refuse getdents 'invalid system call buffer'
refuse getdents62 'invalid system call buffer'
refuse writev 'in one system call: the limit is' --no-limits
refuse console 'in one call: the limit is' --no-limits
refuse slow_audio 'invalid audio mode'
if command -v ffmpeg >/dev/null; then
	refuse large_video '--out cannot record' --out "$work/out"
	refuse fast_video '--out cannot record' --out "$work/out"
fi

reads() {
	name=$1
	jam-run --no-limits --gas 2e9 --root "$work/$1" "$work/hostile.corevm" hostile read >"$work/$1.out" 2>"$work/$1.log"
	grep -q "read $2 bytes" "$work/$1.out"
}
reads root 6
# A port's files cannot bring in others of this machine
ln -s ../secret "$work/root/link"
refuse link 'is a link to a place outside' --root "$work/root"
mkdir "$work/inside" && echo data >"$work/inside/data" && ln -s data "$work/inside/a.txt"
reads inside 5
mkdir "$work/pipe" && mkfifo "$work/pipe/p"
refuse pipe 'is not a file or a directory' --root "$work/pipe"

# A space in the path would make clean remove another directory. Only dry runs here
name=spaces
mkdir -p "$work/my kit/port" "$work/port"
cp port.mk "$work/my kit/"
printf 'NAME = x\nBUILD = true\nBINARY = x\ninclude ../port.mk\n' >"$work/my kit/port/Makefile"
if (cd "$work/my kit/port" && make -n clean) >"$work/spaces.log" 2>&1; then false; fi
grep -q 'has a space' "$work/spaces.log"
printf 'NAME = x\nBUILD = true\nBINARY = x\ninclude %s/port.mk\n' "$PWD" >"$work/port/Makefile"
if make -n -C "$work/port" clean OUT="$work/a b" >"$work/out.log" 2>&1; then false; fi
make -n -C "$work/port" clean OUT="$work/ab" >"$work/out.log" 2>&1
grep -qF "\"$work/ab\"" "$work/out.log"
echo "ok      hostile programs, files and paths"
