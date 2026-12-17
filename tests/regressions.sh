#!/bin/bash
# Keep the original reproducers executable. Check guest results, including traps and exit status.
set -Eeuo pipefail
cd "$(dirname "$0")/.."
export PATH="$PWD/sysroot/bin:$PATH"
mkdir -p build/tests
work=$(mktemp -d "$PWD/build/tests/regressions.XXXXXX")
trap 'echo "FAILED  $name (see $work)" >&2' ERR
mkdir -p "$work/root/d"
printf 'file A\n' >"$work/root/a.txt"
printf 'file B\n' >"$work/root/b.txt"
printf 'file X\n' >"$work/root/d/x.txt"

build() {
	name=$1
	local compiler=jam-cc ext=c
	local options=()
	case $name in
		promise) compiler=jam-c++; ext=cpp ;;
		sdl_*) options=(-Isysroot/include/SDL2 -lSDL2) ;;
	esac
	"$compiler" -w -O2 -g "tests/known-issues/$name.$ext" ${options[@]+"${options[@]}"} -o "$work/$name.elf"
	jam-link -g "$work/$name.elf" -o "$work/$name.corevm"
}

run() {
	local expected=$1 status=0
	shift
	jam-run --root "$work/root" --gas 2e9 "$@" "$work/$name.corevm" "$name" < /dev/null >"$work/$name.out" 2>"$work/$name.log" || status=$?
	test "$status" = "$expected"
}
contains() { grep -Fq -- "$1" "$work/$name.out"; }
logged() { grep -Fq -- "$1" "$work/$name.log"; }
check() { build "$1"; run 0; contains "$2"; logged 'exited with code 0'; echo "ok      $name"; }

check getlk 'F_GETLK 0: free'
contains 'F_GETFD 1'
check pwrite_negative 'the heap is still right'
test "$(grep -c -- '-1 Invalid argument' "$work/$name.out")" = 5
check stale 'read 12 bytes, size 12'
contains 'FILE B'
check same_inode '0 new files are the same file as a.txt'
contains 'the same inode'
check small_stack 'rmdir with a stack of 8192 bytes: 0 bytes below'
test "$(grep -c ': 0 bytes below' "$work/$name.out")" = 12
check cancel1 'read 6 file A'
contains 'usleep 0'
check signals 'signals and deferred cancellation ok'
check main_exits 'thread 2 done'
contains 'thread 1 done'
check copy_range 'copied 200000, at 200000 and 200000'
contains 'the same 1'
contains 'sendfile 2, at 7 and 0'
contains 'it is A'
contains 'overlap -1 Invalid argument'
contains 'to a file that is only read -1 Bad file descriptor'
check stack_size 'limit 1, size 1, contains this 1'
contains 'all of it can be used 1'
contains 'the number of the process 1'
jam-link "$work/stack_size.elf" --stack 300000 -o "$work/stack_size.corevm"
jam-run "$work/stack_size.corevm" stack_size 303104 >"$work/stack_size.out" 2>"$work/stack_size.log"
contains 'limit 1, size 1, contains this 1'
echo "ok      the size of the stack given to jam-link"
mkdir "$work/root/many"
long=$(printf 'x%.0s' $(seq 90))
for i in $(seq 300); do : >"$work/root/many/${long:0:$((i % 90 + 1))}$i"; done
: >"$work/root/many/1"
build many_files
jam-run --root "$work/root" "$work/many_files.corevm" many_files 301 >"$work/many_files.out" 2>"$work/many_files.log"
contains 'found all of them 1'
contains 'goes back to the middle 1'
contains 'and on to the end 1'
contains 'cannot be removed: Directory not empty'
echo "ok      many_files"
build heap_limit
run 0 --env JAM_HEAP=5000000
contains 'malloc fails 1, after 4 MB'
contains 'and works again 1'
run 1
logged 'of memory: with more than'
echo "ok      heap_limit"
check twice 'a == b: 0, a holds "data of a"'
contains 'c holds "data of c"'
build heap_end
run 0
logged 'exited with code 0'
echo "ok      oversized unmap preserves the stack"
build trim
run 0 --refine-gas 5e7
contains 'second page: 7'
grep -Eq '^network  ([2-9]|[1-9][0-9]+) package' "$work/$name.log"
echo "ok      trim across packages"
build exit
run 3
logged 'exited with code 3'
echo "ok      guest exit status"
check readdir_twice '2 files, a.txt has 16 bytes'
check seekdir 'the last one, right'
check rmdir_mkdir 'unlink file 0, mkdir with its name 0, stat 0'
check null_path 'open -1 Bad address'
check seek_data 'SEEK_DATA 0, SEEK_HOLE 10'
contains 'whence 99: -1'
contains 'size 10'
check paths 'w has 5 bytes'
grep -Eq 'open\("a.txt/x".* -1 Not a directory' "$work/$name.out"
grep -Eq 'open\(name,.* -1 Filename too long' "$work/$name.out"
check robust EOWNERDEAD
check futex_until 'timed out 1 after 1 s'
contains 'past 1'
contains 'woken'
check pause 'the worker ends the program'
for wait in select poll; do
	jam-run --gas 2e9 "$work/$name.corevm" pause "$wait" </dev/null >"$work/$name.out" 2>"$work/$name.log"
	contains 'the worker ends the program'
	logged 'exited with code 0'
done
echo "ok      indefinite poll and select"
check nonblock 'read without waiting: -1'
check dup_console POLLNVAL
if contains 'wrong: a number that is taken'; then exit 1; fi
check sleep_forever 'the other thread ends the program'
contains 'negative: -1 Invalid argument'
check mmap1 'MAP_FIXED gives Invalid argument'
contains 'zero length: Invalid argument'
contains 'the rest: 2 2'
check promise 42
contains 73
check sdl_readpixels 'whole window: 0 ff0000ff'
build sdl_audio
run 0 --env JAM_AUDIO=12000
logged 'audio    12000 Hz'
logged 'exited with code 0'
echo "ok      legacy SDL audio rate"
check atom0 ok
build trap4
run 1
logged 'the program trapped'
test "$(cat "$work/$name.out")" = before
echo "ok      trap4"
build inl
run 1 --profile
logged 'inl.c:5:'
echo "ok      crash line"
build input
printf '\377\nx\n' | jam-run --no-limits --seconds 1 "$work/$name.corevm" input >"$work/$name.out" 2>"$work/$name.log"
logged 'exited with code 0'
echo "ok      binary input without package limits"
build strtok_keys
run 0 -t a
contains 'four'
contains '1 key events'
build keys_long
jam-run -t "$(printf '%0300d' 0)" -t Return "$work/$name.corevm" keys 1 >"$work/$name.out" 2>"$work/$name.log"
contains 'Return down'
echo "ok      keyboard messages"
build keys_time
for hold in 1e30 nan -5; do
	run 0 -t "Up:$hold Down"
	test "$(tr '\n' ' ' <"$work/$name.out")" = 'Up down Up up Down down Down up '
done
echo "ok      keys with impossible times"
build buffer
run 1
logged 'invalid system call buffer'
echo "ok      invalid host buffer"
build big
if jam-run "$work/$name.corevm" big >/dev/null 2>"$work/$name.log"; then echo 'oversized package accepted' >&2; exit 1; fi
logged '3072 export segments'
build flood
jam-run "$work/$name.corevm" flood >/dev/null 2>"$work/$name.log"
logged 'all written'
logged 'exited with code 0'
check churn done
grep -Eq 'of 2[56][0-9] pages' "$work/$name.log"
echo "ok      package limits and memory accounting"
