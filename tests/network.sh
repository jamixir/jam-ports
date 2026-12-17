#!/bin/bash
# Opt-in integration. Start a fresh network after each continuous video workload.
set -euo pipefail
cd "$(dirname "$0")/.."
if [ "$#" = 0 ]; then set -- sqlite leveldb zork lua gameboy doom tyrian; fi
for port; do
	case "$port" in
		sqlite|leveldb|gameboy|doom|tyrian|zork|lua|bitcoin) ;;
		*) echo "Unknown port: $port" >&2; exit 1 ;;
	esac
	make -s -C "ports/$port" all
done

run=
video_ready() {
	awk '/OutOfGas/ && $5 > 0 && $7 > 1 {n++} END {exit n < 3}'
}
stop_network() {
	[ -n "$run" ] || return 0
	if [ "$(cd build/net-runs/current && pwd -P)" != "$run" ]; then
		echo "The active run has changed. Check $run/stopped." >&2
		return 1
	fi
	bin/jam-net down
	grep -q '^requested,' "$run/stopped" || return 1
	run=
}
trap stop_network EXIT
for port; do
	if [ -z "$run" ]; then
		bin/jam-net up
		run=$(cd build/net-runs/current && pwd -P)
	fi
	case "$port" in
		gameboy|doom|tyrian) expect=OutOfGas ;;
		lua|zork) expect=WaitingForInput ;;
		*) expect=Halt ;;
	esac
	log="$run/$port.deploy"
	if [ "$port" = lua ]; then
		# Use the interpreter's read-eval-print loop instead of the endless demo script.
		bin/jam-net deploy build/lua/lua.corevm -- lua -i >"$log" 2>&1 || { tail "$log"; exit 1; }
	else
		make -s -C "ports/$port" deploy >"$log" 2>&1 || { tail "$log"; exit 1; }
	fi
	id=$(sed -n 's/^Service id: \([0-9][0-9]*\).*/\1/p' "$log" | tail -1)
	test -n "$id" && grep -q '^VM ID: 0' "$log" || { tail "$log"; exit 1; }
	echo "Checking $port in service $id"
	for _ in $(seq 100); do
		test ! -e "$run/stopped" || { cat "$run/stopped"; exit 1; }
		activity=$(bin/jam-net stats "$id" 50)
		if echo "$activity" | grep -Eq 'refine failed|Panic|Trap|Fault'; then echo "$activity"; exit 1; fi
		if echo "$activity" | grep -q "$expect"; then
			if [ "$expect" != OutOfGas ] || echo "$activity" | video_ready; then break; fi
		fi
		sleep 2
	done
	echo "$activity"
	echo "$activity" | grep -q "$expect" || { echo "Missing $expect for $port"; exit 1; }
	if [ "$expect" = OutOfGas ]; then
		# Require a stream of actual output, not just a loop burning gas.
		echo "$activity" | video_ready
	fi
	python3 tests/finality.py "$run" "$port" "$id"
	if [ "$expect" = OutOfGas ]; then stop_network; fi
done
stop_network
