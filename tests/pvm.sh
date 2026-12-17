#!/bin/bash
# jam-run on a PVM that somebody chose: it accepts one with the interface of JIP-9, from a file or an address,
# and says what is wrong with anything else.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/pvm.XXXXXX")
trap 'echo "FAILED  choice of PVM: $name (see $work)" >&2' ERR
case "$(uname -s)" in Darwin) ext=dylib ;; *) ext=so ;; esac
# A copy of the tools, so that downloads go to the test's directory
mkdir -p "$work/sysroot/bin" "$work/other/lib"
cp sysroot/bin/jam-run "$work/sysroot/bin/"
run="$work/sysroot/bin/jam-run"
unset JAM_PVM

# With no PVM installed, the only one is the one chosen
ours=$(ls "$PWD"/sysroot/pvm/libjamixir_pvm.*)
cp "$ours" "$work/other/lib/libother.$ext"
other="$work/other/lib/libother.$ext"
tar -czf "$work/other.tar.gz" -C "$work" other
sysroot/bin/jam-cc -O2 -w tests/memory.c -o "$work/elf"
sysroot/bin/jam-link "$work/elf" -o "$work/program.corevm"
sysroot/bin/jam-run "$work/program.corevm" >"$work/expected" 2>"$work/expected.log"

accept() {
	name=$1
	JAM_PVM=$2 "$run" "$work/program.corevm" >"$work/$name.out" 2>"$work/$name.log"
	cmp "$work/expected" "$work/$name.out"
	grep -qF "pvm      $2" "$work/$name.log"
}
accept file "$other"
accept address "file://$other"
accept archive "file://$work/other.tar.gz"
name=option; "$run" --pvm "$other" --check-pvm >"$work/option.out"
name=again; echo broken >"$other"
accept address "file://$other"  # already downloaded
name=again; if JAM_PVM="file://$other" "$run" --check-pvm 2>"$work/again.log"; then exit 1; fi

refuse() {
	name=$1
	local status=0
	JAM_PVM=$2 "$run" "$work/program.corevm" >"$work/$name.out" 2>"$work/$name.log" || status=$?
	test "$status" = 1
	test ! -s "$work/$name.out"
	grep -qF -- "$3" "$work/$name.log"
}
refuse none "" "no PVM is installed"
refuse path "$work/nothing" "there is no PVM library at $work/nothing"
echo '<html>' >"$work/page"
refuse page "file://$work/page" "is a web page"
refuse text "$work/page" "cannot be loaded on this machine"
refuse gone "file://$work/nothing" "cannot download"

# Our PVM behind functions that do something else
fake() {
	name=$1
	cc -shared -fPIC -w -DREAL="\"$ours\"" "-D$1" tests/pvm/fake.c -o "$work/$1.$ext" -ldl
	refuse "$1" "$work/$1.$ext" "does not implement JIP-9: $2"
}
fake MISSING "it does not export pvm_host_return, pvm_zero"
fake NOTHING "a new machine has to be all zeros"
fake CRASHES "it crashed"
fake HANGS "a program of six instructions did not end"
fake NO_GAS "with no gas the program should stop with OutOfGas"
fake FAULT_IS_PAGE "on a page without access the program should stop with Fault { page: 131072 }, not Fault { page: 32 }"

name=gas
cc -shared -fPIC -w -DREAL="\"$ours\"" -DDEAR tests/pvm/fake.c -o "$work/dear.$ext" -ldl
JAM_PVM="$work/dear.$ext" "$run" --check-pvm >"$work/gas.out" 2>"$work/gas.log"
grep -qF "warning: this PVM charges 102 gas" "$work/gas.log"
echo "ok      choice of PVM"
