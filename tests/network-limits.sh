#!/bin/bash
# Live cutoff checks on disposable six-node sessions. No deployments or old database reuse.
set -euo pipefail
cd "$(dirname "$0")/.."
trip() {
	local expected=$1 setting=$2 old run
	old=$(readlink build/net-runs/current || true)
	if env "$setting" bin/jam-net up; then
		bin/jam-net down
		echo "Network unexpectedly passed the $expected limit" >&2
		exit 1
	fi
	run=$(readlink build/net-runs/current)
	[ "$old" != "$run" ] || { echo "Did not launch a new test session" >&2; exit 1; }
	run="build/net-runs/$run"
	grep "^$expected limit," "$run/stopped"
	[ -z "$(find "$run" -maxdepth 1 -name 'databases-*' -print)" ]
	echo "ok      $expected stop and scratch cleanup"
}
trip RAM JAM_NET_RAM_MIB=256
trip disk JAM_NET_DISK_MIB=1
