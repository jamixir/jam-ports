#!/bin/bash
# The JavaScript port: its demo, the limits of memory and stack, some of the engine's own tests and bin/jam-js.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/sysroot/bin:$PATH"
mkdir -p build/tests
make -s -C ports/javascript >build/javascript.log 2>&1
work=$(mktemp -d "$PWD/build/tests/javascript.XXXXXX")
trap 'echo "FAILED  $name (see $work)" >&2' ERR
out="$work/out"
run() { jam-run --gas 3e10 "$@" >"$out" 2>"$work/log" </dev/null; }
contains() { grep -Fq -- "$1" "$out"; }

js() { run --env JAM_HEAP=10485760 --root "$root" build/javascript/javascript.corevm qjs "$@"; }
name="JavaScript's demo" root=ports/javascript/files
js --std _jam.js demo.js
contains '2^256 = 115792089237316195423570985008687907853269984665640564039457584007913129639936'
contains 'written by JavaScript, inside the PVM'
contains "caught: cannot read property 'x' of null"
test "$(grep -n waited "$out" | cut -d' ' -f2 | tr '\n' ' ')" = '100 200 300 '
contains 'all done, in time'
echo "ok      $name"

name="JavaScript's limits" root=$work
cat >"$work/limits.js" <<'JS'
let depth = 0;
const deeper = () => { depth++; deeper(); };
try { deeper(); } catch (error) { console.log(error.name, depth > 500); }
new ArrayBuffer(1 << 25);  // the engine ends the script
JS
if js limits.js; then false; fi
contains 'RangeError true'
grep -q 'InternalError: out of memory' "$work/log"
echo "ok      $name"

# The engine's own tests come with its source. test_std needs other processes.
sources=(build/src/javascript-*/tests)
name="QuickJS's own tests" root=$(dirname "${sources[0]}")
for test in language closure bigint loop bjson array_to_gc base64 queue_microtask worker domexception; do
	js "tests/test_$test.js"
done
echo "ok      $name"

name="A script for Node.js, with its files"
bin/jam-js --with tests/javascript/lib --with tests/javascript/data.json --with tests/javascript/node_modules \
	tests/javascript/commonjs.js one "two words" >"$out" 2>"$work/log" </dev/null
diff tests/javascript/commonjs.txt "$out"
grep -q 'to the errors' "$work/log"
echo "ok      $name"

name="A script with modules"
bin/jam-js --with tests/javascript/lib --with tests/javascript/data.json tests/javascript/modules.js >"$out" 2>"$work/log" </dev/null
contains '42 b {"k":[1,2]}'
contains 'waited'
echo "ok      $name"

name="Errors say where they are"
if bin/jam-js tests/javascript/fails.js >"$out" 2>"$work/log" </dev/null; then false; fi
grep -Fq "cannot read property 'x' of null" "$work/log"
grep -Fq 'at boom (/fails.js:3:3)' "$work/log"
if grep -q '_jam.js' "$work/log"; then false; fi
if bin/jam-js tests/javascript/none.js 2>"$work/log"; then false; fi
grep -q 'is not a file' "$work/log"
echo "ok      $name"
