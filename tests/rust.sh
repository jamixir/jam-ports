#!/bin/bash
# Rust with its standard library, through bin/jam-cargo, and ripgrep. What they print is compared with this machine.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
top=$PWD
mkdir -p build/tests
work=$(mktemp -d "$top/build/tests/rust.XXXXXX")
trap 'echo "FAILED  $name (see $work)" >&2' ERR
unset CFLAGS CPPFLAGS LDFLAGS
jam() { (cd tests/rust && CARGO_TARGET_DIR="$top/build/tests/rust" "$top/bin/jam-cargo" "$@") >"$work/out" 2>"$work/log" </dev/null; }

name="Rust's standard library"
status=0
(cd tests/rust && CARGO_TARGET_DIR="$top/build/tests/rust-native" cargo build --quiet --release --bin standard)
mkdir "$work/files"
(cd "$work/files" && "$top/build/tests/rust-native/release/standard" one two) >"$work/native" || status=$?
if jam run --release --bin standard -- one two; then false; fi
diff "$work/native" "$work/out"
grep -q "exited with code $status" "$work/log"
echo "ok      $name"

name="A panic says where it was"
if jam profile --bin panics; then false; fi
grep -q 'panics.rs:2:' "$work/log"
grep -q 'panics::third\|panics::main' "$work/log"
echo "ok      $name"

name="The limit of memory"
if jam run --release --bin memory; then false; fi
grep -q 'memory allocation of 100000 bytes failed' "$work/log"
echo "ok      $name"

name="cargo test"
jam test --release --bin panics
grep -q '2 passed; 0 failed' "$work/out"
echo "ok      $name"

name="ripgrep"
make -C ports/ripgrep run >"$work/out" 2>"$work/log"
grep -q '^2:toast with strawberry jam' "$work/out"
grep -q '^1:We had a jam session' "$work/out"
echo "ok      $name"
