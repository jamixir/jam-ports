#!/bin/bash
# Opt-in integration. Start a fresh network after each continuous video workload.
# Use tests/network.sh --watch PORT to keep one verified VM visible until Ctrl+C.
set -euo pipefail
cd "$(dirname "$0")/.."
watch=0
if [ "${1:-}" = --watch ]; then
	shift
	if [ "$#" != 1 ]; then
		echo "Usage: tests/network.sh --watch PORT (one port, e.g. gameboy)" >&2
		exit 2
	fi
	watch=1
fi
if [ "$#" = 0 ]; then set -- sqlite leveldb zork lua gameboy doom tyrian; fi
for port; do
	case "$port" in
		sqlite|leveldb|gameboy|doom|tyrian|zork|lua|bitcoin|javascript|ripgrep) ;;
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
	local owned=$run
	run=
	if [ -f "$owned/stopped" ]; then
		cat "$owned/stopped"
	else
		if [ "$(cd build/net-runs/current && pwd -P)" != "$owned" ]; then
			echo "The active run has changed. Check $owned/stopped." >&2
			return 1
		fi
		bin/jam-net down || return 1
	fi
	grep -q '^requested,' "$owned/stopped"
}
trap 'trap "" INT TERM HUP; stop_network || exit 1' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'exit 129' HUP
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
	id=$(sed -n 's/^Service id: \([0-9a-f][0-9a-f]*\).*/\1/p' "$log" | tail -1)
	test -n "$id" && grep -q '^VM ID: 0' "$log" || { tail "$log"; exit 1; }
	echo "Checking $port in service $id"
	if [ "$watch" = 1 ]; then
		echo "Open http://127.0.0.1:4173 and select service $id, VM 0 under VMs. Press Ctrl+C to stop the network."
	fi
	for _ in $(seq 100); do
		test ! -e "$run/stopped" || exit 1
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
	python3 tests/finality.py "$run" "$port" "$((16#$id))"
	if [ "$watch" = 1 ]; then
		# Once verification passes, Ctrl+C is a successful end to the viewing session.
		trap 'echo; exit 0' INT
		echo "Checks passed. Watching $port until Ctrl+C or a supervisor limit (default 15 minutes from startup)."
		echo "For RAM and disk usage, run bin/jam-net resources in another terminal."
		while [ ! -e "$run/stopped" ]; do sleep 2; done
	elif [ "$expect" = OutOfGas ] && [ "$#" = 1 ]; then
		echo "To keep the monitor open after checks, run tests/network.sh --watch $port"
	fi
	if [ "$expect" = OutOfGas ]; then stop_network; fi
done
stop_network
