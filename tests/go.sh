#!/bin/bash
# Go through WebAssembly: the demo with TinyGo and with Go's own compiler, a tour of the language that must print
# on the PVM what TinyGo prints on this machine, errors, and what bin/jam-wasm refuses. Needs TinyGo and Go 1.21+.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/go.XXXXXX")
trap 'echo "FAILED  $name (see $work)" >&2' ERR
out="$work/out"
export GOFLAGS="${GOFLAGS:+$GOFLAGS }-buildvcs=false"
demo() {
	grep -Fq 'Hello from Go, inside the PVM. Arguments: [one two words]' "$out"
	grep -Fq '10 goroutines sent their squares, which add up to 385' "$out"
	grep -Fq '10 different words, "the" 3 times, first "and"' "$out"
	grep -Fq 'the file says: written by Go, inside the PVM' "$out"
	grep -Fq 'slept 250ms' "$out"
}

name="Go's demo, with TinyGo"
bin/jam-go ports/go/demo.go one "two words" >"$out" 2>"$work/log" </dev/null
demo
echo "ok      $name"

name="Go's demo, with Go's own compiler"
bin/jam-go --gc ports/go/demo.go one "two words" >"$out" 2>"$work/log" </dev/null
demo
echo "ok      $name"

name="A tour of Go, the same as on this machine"
mkdir "$work/here"
cp tests/go/tour.go tests/go/data.txt "$work/here"
(cd "$work/here" && tinygo build -o ../tour-here tour.go && ../tour-here x "y z") >"$work/here.txt" 2>"$work/here.log" </dev/null
bin/jam-go --with tests/go/data.txt tests/go/tour.go x "y z" >"$out" 2>"$work/log" </dev/null
checks() { grep -E '^[a-z_0-9]+: ' "$1"; }
test "$(checks "$work/here.txt" | wc -l)" -ge 38
diff <(checks "$work/here.txt") <(checks "$out")
echo "ok      $name"

name="A panic says what, and ends the program"
cat >"$work/fails.go" <<'GO'
package main

import "fmt"

func boom(items map[string]int) int { return items["missing"] / len(items) }

func main() {
	fmt.Println("before")
	fmt.Println(boom(map[string]int{}))
}
GO
if bin/jam-go "$work/fails.go" >"$out" 2>"$work/log" </dev/null; then false; fi
grep -Fxq before "$out"
grep -Fq 'panic: runtime error: integer divide by zero' "$out" "$work/log"
if bin/jam-go --gc "$work/fails.go" >"$out" 2>"$work/log" </dev/null; then false; fi
grep -Fq 'fails.go:5' "$out" "$work/log"
echo "ok      $name"

name="Only programs for WASI"
cat >"$work/env.wat" <<'WAT'
(module (import "env" "log" (func $log (param i32))) (func (export "_start") (call $log (i32.const 1))))
WAT
toolchain/wabt/bin/wat2wasm "$work/env.wat" -o "$work/env.wasm"
if bin/jam-wasm "$work/env.wasm" 2>"$work/log"; then false; fi
grep -Fq 'it imports from env' "$work/log"
cat >"$work/library.wat" <<'WAT'
(module (func (export "add") (param i32 i32) (result i32) (i32.add (local.get 0) (local.get 1))))
WAT
toolchain/wabt/bin/wat2wasm "$work/library.wat" -o "$work/library.wasm"
if bin/jam-wasm "$work/library.wasm" 2>"$work/log"; then false; fi
grep -Fq 'it has no _start' "$work/log"
echo "ok      $name"
