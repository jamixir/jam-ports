# Six local Jamixir validators

These tests use the tiny Jamixir release, Jamboree and CoreVM 0.2.0 on macOS arm64.
All validators run on the same development machine. This is a local development chain.

## Run a test

Configure the [binary paths](guide.md#6-a-jam-network-on-your-machine). Build the toolchain
first. Start with a stopped network and run from the repository root.

```sh
python3 -B tests/watch.py             # offline resource and finality tests
tests/network-limits.sh              # deliberate RAM and disk trips on fresh sessions
tests/network.sh sqlite leveldb       # one supervised session
tests/network.sh --watch gameboy      # keep one VM visible after the checks pass
tests/network.sh                      # seven programs, one after the other
tests/bitcoin.sh                      # local Bitcoin validation, including a console submission
tests/network.sh bitcoin              # Bitcoin inside a live JAM service
```

The suite runs the standard ports. Lua uses its interactive prompt. Each continuous video workload
ends its session so two video guests never run together. Use `bin/jam-net resources` in a second
terminal for the latest sample. The test stops on deployment failure, a guest trap, missing output,
failed finality or a resource trip.

### Watch one port

`tests/network.sh gameboy` stops after three productive video packages and a successful finality check.
Use `tests/network.sh --watch gameboy` to keep watching after those checks. Open the
[monitor](http://127.0.0.1:4173), choose the printed service and VM under *VMs*, click *Apply* and
click the picture for sound. Press **Ctrl+C** in the launching terminal to stop the session and clean up its databases.

`--watch` takes one port. The [supervisor limits](#resource-controls-and-recovery) still apply, including
the default 15 minutes from startup. For a longer session, use `JAM_NET_DURATION=30m tests/network.sh --watch gameboy`.
The RAM and disk thresholds stay in effect. For keyboard controls, use the [manual input setup](guide.md#playing-live)
to register the monitor key before deployment.

### What the checks prove

1. The builder reports `Halt` for batch programs, `WaitingForInput` for consoles, or successive
   `OutOfGas` slices for long-running video. Each of three video slices must export multiple segments.
   Running out of gas ends a slice. The next package resumes the guest.
2. After seeing that outcome, `tests/finality.py` waits for at least three more slots. It walks the
   faster validators’ finalized headers back to the slowest tip, checks the six hashes and compares
   the service account returned by `serviceData`. It records the common block, observed tips and a
   SHA-256 digest of the account. A disagreement is an error.
3. The web monitor shows actual guest output. A matching JAM block alone cannot prove a query
   returned the right answer. For the Bitcoin batch, a failed guest check also traps the VM.

## Observations on 16 December 2026

The first five checks compared the six current finalized headers directly. The later tests also
compare service accounts and allow for different tip heights. Slot numbers below identify a
checkpoint observed after execution. They are specific to these runs.

| Workload | Builder and monitor observations | Common finalized slot |
|---|---|---:|
| SQLite | One package, `Halt`, integrity check returned `ok` | 10285860 |
| LevelDB | Resumed in a second package, `Halt`, C API test printed `PASS` | 10285875 |
| Zork | `WaitingForInput`, West of House and the prompt appeared | 10285889 |
| Lua | `WaitingForInput`, Lua 5.4.9 prompt appeared | 10285902 |
| Game Boy | First three slices exported 374, 412 and 381 segments. The monitor displayed the game | 10285918 |
| Tyrian | First three slices exported 114, 1,049 and 1,486 segments. The opening logo appeared | 10285986 |
| DOOM | First three slices exported 198, 380 and 380 segments. The unpatched title screen appeared | 10286014 |
| Game Boy rerun | Same first three segment counts, with matching service accounts | 10286043 |
| Bitcoin | One package, `Halt`. Mako rejected a bad nonce, verified height 10 and reopened its database | 10286068 |

### Resource measurements

| Session | Peak RSS (MiB) | Peak run directory (MiB) | Outcome |
|---|---:|---:|---|
| Five workloads above | 1,988.0 | 360.6 | Stopped after five checkpoints |
| Deliberate 256 MiB trip | 782.0 | 2.3 | Supervisor stopped at the first high sample |
| DOOM with 256 cache entries | 2,640.6 | 488.6 | Video rendered. Same-tip polling timed out |
| Tyrian | 2,717.2 | 370.0 | Matching service accounts |
| DOOM rerun | 2,043.4 | 347.1 | Matching service accounts |
| 256 MiB trip | 778.4 | 2.3 | RAM stop and storage cleanup |
| 1 MiB disk trip | 779.1 | 2.3 | Disk stop and storage cleanup |
| Game Boy rerun | 1,586.5 | 180.5 | Matching service accounts |
| Bitcoin | 1,142.8 | 64.9 | Matching service accounts |

The first run started with six validators using about 770 MiB combined. At peak the node process
tree used 1,904.3 MiB, the builder 80.1 MiB and the web monitor 3.5 MiB. Direct readings of the
six Erlang VMs showed peak managed memory of 103–112 MiB per node. Resident memory also includes
native allocations, mapped pages, allocator reserves and shared pages. Summed RSS can double count
shared pages. Host pressure stayed normal and swap usage did not increase during this run.

Overlapping bootstrap requests caused a deployment failure during the first session. The launcher now serializes
deployments. The 256-entry DOOM trial logged transient missing dependencies and co-sign resets under
load. Tips advanced at different times and could skip intermediate slots between observations. Requiring
identical current tips in one poll timed out. The current test checks a common finalized ancestor.
The smaller trial alone does not establish that the cache setting caused those warnings. The
repeat runs use the standard 1,024 entries. During the Game Boy rerun, a second launch was refused
before starting validators and the original network kept finalizing blocks.

### Bitcoin evidence

The [Mako guest](../ports/bitcoin/README.md) ran in service 1, VM 0. The builder reported 387 pages,
one output segment and `Halt`. The live monitor showed the expected `high-hash` rejection and the Bitcoin
mainnet block hash `000000002c05cc2e78923c34df87fd108b22221ac6076c18f3ade378a4d915e9`.
It then showed the chain reopening at height 10, the successful unspent coinbase check and
`Bitcoin checks passed`. The six finalized JAM histories agreed at slot 10286068, with header
`P3MLZNzR9liebl2j6pVXrloiPNNJUEg+rdtKPTprtkg=` and matching service account bytes.

The guest binary’s SHA-256 was `1e546ad7ccaf1646dcbbe723ad89a00e6861c8f65aee5d01db259839f2df71ed`.
The separate local console test accepted block 11. Neither test used Bitcoin peer connections.

## What fills the disk

In a long session with video, nearly all the data of the nodes was what lets them recover work packages:

| Key family | Share of logical bytes |
|---|---:|
| Validator data-availability shards (`S`) | 92.0% |
| Work-package bundles (`B`) | 7.3% |
| Other values | 0.7% |

Video exports changed memory pages and output segments in every package, so these grow for as long as the program runs. That is
why each session has limits and its own temporary databases. Records of a database in use are never pruned.

## Resource controls and recovery

| Setting | Default | Scope |
|---|---:|---|
| `JAM_NET_RAM_MIB` | 4096 | Combined resident memory of the validators, launcher, builder and monitor |
| `JAM_NET_DISK_MIB` | 2048 | Allocated space in the current run directory |
| `JAM_NET_DURATION` | 15m | Session lifetime. Suffixes are `s`, `m` and `h` |
| `JAM_CACHE_ENTRIES` | 1024 | Per-node key/value cache entry count. The normal Jamixir default is 100,000 |

The node wrapper uses two Erlang schedulers, a 64 MiB program cache and 32/16 MiB memoization
thresholds. It changes settings only inside these node processes. The node cache counts entries,
so it can hold values of different sizes. The RSS check covers native allocations as well.
Polling is approximately every two seconds. Thresholds trigger shutdown and do not prevent brief
overshoots. There are additional stops for abnormal system pressure, more than 512 MiB of new swap,
less than 2 GiB of free disk, a missing process or stalled finality. Linux checks available memory
instead of macOS pressure and has not been tested.

Each `up` creates a private directory in `build/net-runs/`. The `current` symlink points to the
latest launched run. `samples.csv` records process groups, RSS, disk, swap and finalized slot.
The `vm-*.csv` files sample managed memory and cache contents every five seconds. See `builder.log`
and `logs/*/node_*.log` for execution details and `consensus.jsonl` for the six-node comparisons.
`bin/jam-net down` asks the owning supervisor to stop only its own process groups and remove only
the scratch databases for that run. The `stopped` file records the reason and peaks. If shutdown
cannot be confirmed, inspect `watch.log` and the process tree before doing anything with leftover data.
