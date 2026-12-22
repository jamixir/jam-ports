# Running a program on JAM

For games (DOOM, Quake, Tyrian, a Game Boy) and for programs of the terminal (Zork, Lua, SQLite), in C and C++. Programs in
[JavaScript](#javascript), [Elixir](#elixir), [Go and WebAssembly](#go-and-webassembly) and [Rust](#rust) have their own
sections. All the examples here are built **without changing their source code**.

## 1. What happens, in one picture

```
 on your computer                               on the JAM network
 ────────────────                               ──────────────────
 program.c                                      every 6 seconds (a "slot"):
    │ jam-cc   (compiles it for RISC-V)
    ▼                                           ┌─ work package ────────────────────┐
 program.elf                                    │ 1. brings the memory in, as the   │
    │ jam-link (translates it for the PVM)      │    last package left it           │
    ▼                                           │ 2. runs the program until the gas │
 program.corevm ──── jam-net deploy ──────────▶ │    is over                        │
                                                │ 3. sends out the memory that      │
                                                │    changed, pictures, sound, text │
                                                └───────────────┬───────────────────┘
                                                                ▼
                                                  the monitor, a web page, shows it
```

The program knows nothing of this. For it there is one long run: it freezes at the end of a package and
wakes up in the next one, exactly where it stopped.

## 2. The words

| Word | What it is |
|---|---|
| **PVM** | The virtual processor of JAM. Nodes run nothing but its code. |
| **Gas** | Fuel: each instruction burns a little. A package has a tank of a fixed size: 1 billion on the test network, 5 billion in the Gray Paper (G_R). |
| **CoreVM** | A JAM service that plays the part of a minimal operating system: it loads the program, keeps its memory between packages, and takes the pictures, sound and text. It is what runs DOOM. |
| **System call** | How a program asks the system for something: open a file, read the clock, start a thread. |
| **Driver** | Here, the code that answers those requests inside JAM. The drivers are in `drivers/`. |
| **SDL2** | The library that most games in C use for picture, sound and keyboard. |
| **BEAM** | The virtual machine of Erlang and Elixir. On JAM, AtomVM plays its part. |
| **WebAssembly** | A format of programs that many languages can produce. The kit turns it into C. |
| **WASI** | What a WebAssembly program asks of its system: files, a clock, its arguments. |

## 3. Will my program work?

| If it uses | Then |
|---|---|
| C, files, the terminal | Yes |
| C++ | Yes, but a `throw` ends the program, even inside a `try` |
| SDL2, or SDL2_mixer with WAV, Ogg, MP3 or FLAC | Yes. MIDI music is silent: it is why DOOM has effects and no music |
| Threads | Yes. They take turns, see [limits](#11-limits) |
| More than 11.8 MB of memory | No. With `HEAP` in its Makefile, `malloc` fails before that, and the program can say so |
| `pipe` and `socketpair` | Yes, between threads |
| Network sockets, other processes, OpenGL, libraries loaded while it runs | No |
| Rust, JavaScript, Elixir, Go, WebAssembly | Yes, with what each [section](#10-what-runs-today) says |

Network sockets will never work. Every validator has to repeat the run and get the same result, so a program cannot
talk to the outside while it runs.

## 4. What DOOM needed, and who does it now

The first port of DOOM was made by hand: about 700 lines, for DOOM alone. Each of those adaptations is now a
driver that serves any program.

| Problem | Why | Solved by |
|---|---|---|
| Clock | JAM has no "now": all validators must see the same time | A virtual clock in `clock.c` advances on reads, sleeps and screen refreshes |
| Picture | There is no graphics card. What goes out is images of 256 colors | `video.c` and SDL2: they convert from any format |
| Sound | There is no sound card | `audio.c`, SDL2 and SDL2_mixer |
| Keyboard | There is none | `keys.c`: keys typed in the monitor, or written in a file `keys.txt` |
| Text input | The same | `console.c`: each message from the monitor is a line. Waiting for one costs no gas |
| Files | CoreVM only reads them | `files.c`: writes, renames and deletes in memory |
| Threads | The PVM does one thing at a time | `threads.c`: one runs until it has to wait, then the next |
| Pipes and pairs of sockets | CoreVM has none | `pipes.c`: they join the threads of the program |
| `float`, `double` | The PVM has no floating point | `float.c`: the common operations cost a third of what they did |
| `memcpy` and family | Gas is charged by block of instructions | `memory.c` |

## 5. Step by step

Follow the [local setup instructions](../README.md#install) first. Run the following commands
from the repository root unless a step says to enter a port directory.

1. **Write `ports/NAME/Makefile`.** This one is the Game Boy, without the tuning and the download of the game:
   ```make
   NAME    = gameboy
   VERSION = 1.0
   LICENSE = MIT
   AUTHOR  = Mahyar Koshkouei
   GIT     = https://github.com/deltabeard/Peanut-GB.git
   REV     = d0bcca771c83a2638c93a9ae61f3d51f226dc905
   BUILD   = make -C examples/sdl2 $(TOOLS) OPT="-O2 -flto"
   BINARY  = examples/sdl2/peanut-sdl
   ROOT    = data
   ARGS    = tobu.gb

   include ../../port.mk
   ```
   `BUILD` is the command that builds **the program's own way**; only the compiler is another.
   `ROOT` is the directory that the program sees as its disk.

   | The program has | BUILD |
   |---|---|
   | a Makefile | `make $(TOOLS)` |
   | CMake | `$(CMAKE) -B build && cmake --build build` |
   | `./configure` | `./configure --host=riscv64-linux-musl $(TOOLS) && make` |
   | a `Cargo.toml` | `$(CARGO)`, with `BINARY = $(RUST_OUT)/PROGRAM` |
   | a few files and nothing else | `jam-cc -O2 -flto *.c -o program` |

2. **Run it locally.** Enter the port directory with `cd ports/NAME` and run `make run`.
   The local PVM predicts the network cost. `make video` also records an MP4.
   To run from the root, use `make -C ports/NAME run`. The network steps below are optional.
3. **Make it cheaper**, if it needs that (section 7).
4. **To deploy on your own machine**, first set up the [network](#6-a-jam-network-on-your-machine).
   Run `bin/jam-net up` and `bin/jam-net status`. Wait for finalized slots on all six validators.
   From the repository root run `make -C ports/NAME deploy`. Note the service ID.
5. **Observe one deployment at a time.** Open [the monitor](http://127.0.0.1:4173) with RPC `ws://127.0.0.1:19800`.
   Use `bin/jam-net stats` for packages and `bin/jam-net resources` for process RSS and disk space.
   Shut the network down with `bin/jam-net down` when finished. This discards the run’s temporary
   databases. [Node tests](node-tests.md) explains the automatic limits and the logs that remain.

### Playing live

1. The first page of the monitor shows an *Input key*. Copy it and run `bin/jam-net key KEY`, **before**
   `make deploy`.
2. In the monitor, choose the VM and press *Maximize*. Click on the picture to turn the sound on.
3. In the tab *Console*, connect to `http://127.0.0.1:18800` and type:
   - to a program of the terminal, a line;
   - to a game, keys: `Up:2 Left_Ctrl Return` holds ↑ for 2 seconds, then presses Ctrl, then Enter.

   The answer comes after a few slots.

The same without a network: `make -C ports/zork run` and type, or `make run JAM_RUN='-t "Up:2 Return"'`.

## 6. A JAM network on your machine

This is optional: `jam-run` is enough to port a program. There are two ways to see it on a network.

### Any network

A `.corevm` file does not depend on this kit. Deploy it on any JAM network with the tools of the
[CoreVM 0.2.0 release](https://github.com/paritytech/polkajam-releases/releases/tag/v0.2.0):

```sh
jamt --rpc ws://HOST:PORT vm new --corevm corevm.jam --root FILES_DIRECTORY PROGRAM.corevm ARGS...
corevm-builder --rpc ws://HOST:PORT        # makes the work packages
corevm-monitor                             # the web page that shows the program
```

### Six Jamixir nodes

`bin/jam-net` starts six validators, a builder and the monitor. Say where its three parts are in a file `config.env`, in the
root of the repository:

```sh
JAMIXIR_RELEASE=/path/to/jamixir     # a "tiny" node release: https://github.com/jamixir/jamixir-releases
JAMBOREE=/path/to/jamboree           # starts the nodes: https://github.com/jamixir/jamboree
JAM_TOOLS=/path/to/release           # the CoreVM 0.2.0 release above, unpacked
```

The public Jamixir releases are for Linux x86-64. This script was tested on macOS and on Linux, with a node built from source.

**Use it only on a network you trust.** The nodes accept requests without a password, on ports 19800 to 19805, and not only from
this machine: anyone on the same Wi-Fi could deploy programs on them. On another network, block these ports with a firewall.

For a quick demo, start with the network stopped and run `tests/network.sh --watch gameboy`.
Open the [monitor](http://127.0.0.1:4173), choose the printed service and VM under *VMs* and click *Apply*.
Press **Ctrl+C** in the terminal to shut down. The same command works with `doom` or `tyrian`.

For manual deployment and [signed keyboard input](#playing-live), manage the session yourself.

```sh
bin/jam-net up                # starts it and waits for the first finalized block
bin/jam-net status            # checks finality on all six nodes
make -C ports/zork deploy     # the monitor is at http://127.0.0.1:4173
bin/jam-net resources         # memory and disk in use
bin/jam-net down
```

**It stops by itself at 4 GiB of memory, 2 GiB of disk or 15 minutes**, so that it cannot exhaust the machine. Stopping
removes the databases of that run. Logs stay in `build/net-runs/`. [Node tests](node-tests.md) has the measurements and
how to change these limits.

If another program has port 18800, start the network with `JAM_BUILDER_PORT=18810 bin/jam-net up`, and connect *Console* to that port.

**On Linux**, the builder can compile programs in place of interpreting them, but needs a right that most systems keep for root.
Without it, `bin/jam-net` tells the builder to interpret. To give it that right until the next boot, before `bin/jam-net up`:

```sh
sudo sysctl -w vm.unprivileged_userfaultfd=1     # any program on this machine gets it, not only the builder
```

**To watch from another computer**, bring the two ports with SSH, and open `http://127.0.0.1:4173` there. The address of the
machine does not work: the monitor needs a page from `127.0.0.1` or with HTTPS.

```sh
ssh -L 4173:127.0.0.1:4173 -L 19800:127.0.0.1:19800 USER@MACHINE
```

### Two programs at the same time

This network has two cores, and each takes one package in a slot. With one builder for each core, two programs run side by side:

```sh
JAM_BUILDERS=2 JAM_NET_RAM_MIB=8192 JAM_NET_DISK_MIB=8192 bin/jam-net up
make -C ports/gameboy deploy                     # service 1, on core 0
make -C ports/doom PATCHED=1 CODEC=4 deploy      # service 2, on core 1
```

Services with an odd number go to core 0, and the others to core 1. In the monitor, choose both under *VMs*.

### How much gas fits on this machine

Each slot brings one package of a program. The builder runs it first, then three of the six nodes refine it at the same time, here
all on one machine. All of it has to fit in the six seconds of the slot: the builder does not start the next package before the
guarantee of the last one is in a block.

```sh
bin/jam-net up
make -C ports/gameboy deploy     # anything that runs out of gas in each package
bin/jam-net refines              # after a minute
```

```
slot       core  arrived  refined  ready   left
10296779   0      0.66 s   1.31 s  1.98 s  4.02 s
10296780   1      0.64 s   1.32 s  1.96 s  4.04 s
10296781   0      1.05 s   1.32 s  2.38 s  3.62 s
17 of 20 packages are full: their refine took at least half of the slowest. The latest guarantee was ready 2.38 s into its slot.
Packages have 1 billion gas. With 0.5 s to spare, and if time grows with gas, this machine has room for about 2.4 billion of this program.
```

`arrived` is when the package reached the first node, after the block and the builder; `ready`, when the other nodes had the
guarantee. This is an Apple M3 Max with Game Boy; DOOM has room for 1.6 to 2 billion. With packages of 3 billion, each guarantee
of DOOM was ready 7.4 to 8.6 s into its slot, and DOOM got a package every two slots at best: 1.5 billion a slot. When only two
of the three nodes sign, the guarantee waits two seconds more for the third, and the estimate comes out lower. The command also
works after the network has stopped, from its logs.

Without a network, `make run` gives the speed of the PVM of the nodes in `gas … in … s on this machine`. It depends on
the program: on the same machine, 0.53 billion gas a second for DOOM and 0.70 for Game Boy. Gas is an estimate of the cycles of a
model processor that does several instructions at once, and the PVM of this machine is an interpreter, which does them one by one.
DOOM needs 30% more instructions of the Mac for each gas. A refine uses one core: more cores run more packages side by side, not one
package faster. So a package of 5 billion takes 7 to 9 seconds to refine, before the builder's part.

On Linux the PVM of the nodes can compile programs to native code, and there 5 billion fit. On an AMD Ryzen AI Max+ 395, with Game
Boy and DOOM at the same time, each refine takes 0.15 to 0.3 s. The guarantee of Game Boy is ready 2 to 3.4 s into the slot, and that of
DOOM 3 to 4.5 s: most of it is the builder, which was interpreting.

## 7. When it is too expensive

`make run` ends with something like this:

```
4,983,223 gas per frame
network  11 package(s) of 1,000,000,000 gas: 55.7 frames each, 31% of real time
```

A game at 30 frames per second needs 180 frames in each package to go at its real speed. Go up one level at a
time, and stop when it is good enough:

| Level | What to do | What it gave, as a share of real time |
|---|---|---|
| 0 | Nothing, only build it | |
| 1 | `make tune` tries options of the compiler. Copy the line with most frames to `FLAGS` | Game Boy 28% → 33% |
| 2 | `AUDIO=12000` or `VIDEO=160x100@15`: less sound, less picture | Tyrian with its patch 24% → 33%, only from the sound. DOOM with its patch 31% → 46%, with `VIDEO=@15` |
| 3 | `make profile` shows the most expensive function. Change that one, in a file for `PATCHES` | DOOM 9% → 31%, Tyrian 15% → 24% |

Use `make tune` for programs built with `-flto` that show pictures. It requires package limits.
The blank line in `tuning.txt` measures the compiler default. A failed trial points to its log and makes
the sweep return a failure. A changed patch or revision gets a fresh source directory automatically.

For DOOM and Tyrian, level 3 is the same short patch. Both draw in 256 colors and convert to 32 bits, and our
driver converted it back. The patch gives us the original picture. `make PATCHED=1 run` uses it.

DOOM's patch also waits for the next frame that goes out (`jam_video_wait_frame`), so it draws no picture that nobody sees. The game
goes on at its own 35 steps a second, whatever the pictures. So fewer pictures make DOOM faster, not slower:

```sh
make -C ports/doom PATCHED=1 VIDEO=@15 run       # or deploy
```

| Pictures per second | Share of real time, 1 billion per package | 1.5 billion |
|---|---|---|
| 30 | 31% | 51% |
| 15 | 46% | 75% |
| 10 | 57% | 88% |
| 8 | 61% | 103% |

These are predictions for the first 24 seconds. On the network, 16 packages at 15 pictures a second and 1 billion sent about 5% less.

With more gas, the output of a package is what ends: 3,072 segments of 4 KB, for pictures, sound and memory. At 5 billion, DOOM fills it
with about 145 pictures of the 180 that 6 seconds need. `CODEC=4` compresses them, from 0, the best picture, to 14. It costs about 15
million gas for each picture, and DOOM then sends all 180:

```sh
make -C ports/doom PATCHED=1 CODEC=4 deploy      # for packages of 5 billion. With 1 billion, it is slower
```

`jam-run` does not know the codec: `make run` with `CODEC` shows neither its gas nor its smaller output.

## 8. When it does not work

1. `make profile` also says where a program crashed, with the functions that led there.
2. `make run JAM_RUN=--no-limits` removes package limits. Without video or package boundaries,
   `--seconds` has no timeline to measure. For a finite test, use `JAM_RUN="--no-limits --gas 2e9"`.
3. Check the last message from `jam-run`. A guest exit returns its status. A requested time or gas stop
   can succeed before the guest reaches its own exit.

| What you see | Why, and what to do |
|---|---|
| `doesn't … resolve to any basic block` | Arithmetic with the address of a function. Build without `-flto`, as SQLite does |
| `the program trapped` | `abort()`, a failed `assert`, a null pointer or code that should never run |
| `every thread waits for another one` | A deadlock |
| `exception: TYPE, what()` | A C++ `throw` |
| `uses … MB of memory` | More than the limit of section 11 |
| `Refine failed: Invalid extrinsic 0`, on the network | The same: too much memory |
| A change to compile-time options has no effect | The kit relinks when the recipe changes. Some upstream Makefiles also require a clean rebuild of their object files |

## 9. Run on your own PVM

`jam-run` does not contain a PVM. When it starts, it loads a library with the C interface of
[JIP-9](https://github.com/polkadot-fellows/JIPs/pull/31). By default that is the Jamixir PVM, which setup installs.
On Linux it needs glibc 2.33 or later, Linux 5.9 or later, and a processor with BMI1, BMI2, LZCNT, POPCNT and FSGSBASE.
To use another one, say where it is:

| Where your PVM is | JAM_PVM |
|---|---|
| A file on this machine | `/whole/path/to/libmy_pvm.dylib` (`.so` on Linux) |
| A GitHub release | `https://github.com/OWNER/REPO/releases/download/TAG/FILE` |
| A file in a GitHub repository | `https://github.com/OWNER/REPO/blob/BRANCH/FILE` |

At an address, the file can be the library or a `.tar.gz` with one library for this system inside.
**A library runs with all your permissions. Use only those you trust.**

```sh
export JAM_PVM=https://github.com/OWNER/REPO/releases/download/TAG/FILE
sysroot/bin/jam-run --check-pvm     # does it implement JIP-9?
make -C ports/zork run              # everything in this shell now uses it: run, video, profile, tune, the tests
tests/run.sh                        # the best test of a PVM: same output as native programs
unset JAM_PVM                       # back to the Jamixir PVM
```

For a single run: `make -C ports/zork run JAM_PVM=...` or `jam-run --pvm ... program.corevm`. Give whole paths to
`make`, because it runs inside the port's directory. The report of each run has a line `pvm` with the one it used.

If you set `JAM_PVM` before `toolchain/setup.sh`, setup does not download the Jamixir PVM. This is also how to run
programs on a system that has no Jamixir library yet.

### When it is not JIP-9

Before each run on a PVM that you chose, `jam-run` checks it and refuses one that fails. The check looks for the 18
functions of the interface, then runs a small program that has to stop in each of the five ways: out of gas, page
fault, host call, halt and panic. It also compares gas, registers, memory and page access on the way.

| Message | Meaning |
|---|---|
| `there is no PVM library at …` | Wrong path |
| `… is a web page` | The address is of a page, not of the file |
| `… cannot be loaded on this machine` | Not a library, or one for another system or processor |
| `… does not implement JIP-9: it does not export …` | These functions are missing |
| `… does not implement JIP-9:` and anything else | The functions exist, but one of them does something else: the message says which |
| `warning: this PVM charges … gas` | It works, but counts gas in another way than a Jamixir node. The program runs; the speeds predicted for the network are wrong |

The check is short. It does not try every instruction, nor what the two functions for standard programs do, because
`jam-run` does not call them.

### To make a library

Export the functions of `pvm.h`, which is at the end of the JIP, from a shared library. In Rust that is `crate-type = ["cdylib"]` and
`#[no_mangle] pub extern "C"`; in C, `cc -shared -fPIC`. A static library (`.a`) does not work.

### Good to know

- An address is downloaded once. `jam-run --check-pvm` downloads it again, for one like `releases/latest/download/…`.
- This is only for `jam-run`. After `make deploy` the program runs on the PVM of the nodes.
- `make profile` needs a PVM that charges each block of instructions when it enters it, as the Gray Paper says since
  version 0.8. With another one its report is not reliable.

## 10. What runs today

### Local compiler comparison

Each sweep tried the default and twelve linker settings. The table shows separate confirmation runs
with the reviewed drivers, 24 seconds of video and a modeled one-billion-gas package. Higher is better.
The runner averages complete middle packages when there are at least three. These are local predictions.

| Build | Default frames per package | Selected frames per package | Selected setting |
|---|---:|---:|---|
| Game Boy | 49.5 | 60.0 | Partial unrolling, thresholds 3000 and 600 |
| DOOM | 14.5 | 16.3 | Runtime loop unrolling |
| DOOM, `PATCHED=1` | 46.6 | 55.6 | Runtime loop unrolling |
| Tyrian | 28.9 | 29.3 | Partial unrolling, both thresholds 300 |
| Tyrian, `PATCHED=1 AUDIO=12000` | 60.8 | 61.4 | Inlining threshold 500 |

Reproduce the sweeps from the repository root. For a single comparison, replace `tune` with
`run FLAGS=` for the baseline and `run` for the selected flags.

```sh
make -C ports/gameboy SECONDS=24 tune
make -C ports/doom SECONDS=24 tune
make -C ports/doom SECONDS=24 PATCHED=1 tune
make -C ports/tyrian SECONDS=24 tune
make -C ports/tyrian SECONDS=24 PATCHED=1 AUDIO=12000 tune
```

### Monitored network tests

`tests/network.sh` checks seven programs with six live Jamixir nodes, and also JavaScript, ripgrep or Bitcoin when it names
them. JavaScript, Elixir and Go were seen with the `--network` option of their commands. The
[results](node-tests.md) distinguish guest output, builder outcomes and agreement on a new finalized block.
The separate [Bitcoin node](../ports/bitcoin/README.md) exercises Mako’s chain and database code in the guest.

### Speed of the games, and what was seen on the network

These 24-second runs are from before the last driver fixes, except those of Game Boy, Quake and DOOM with its patch. Speeds are estimates from the model fitted to
288 network packages. The last column records what was seen on a network of six nodes.

| Game | Gas per frame | Speed, 1 billion per package | Speed, 5 billion | Seen on the network |
|---|---|---|---|---|
| Game Boy (Tobu Tobu Girl) | 12.5 M | 33% | 163% | yes |
| Tyrian | 20.0 M | 15% | 79% | yes |
| Tyrian, `PATCHED=1 AUDIO=12000` | 6.7 M | 33% | 99% | yes |
| DOOM | 30.9 M | 9% | 65% | yes |
| DOOM, `PATCHED=1` | 5.1 M | 31% | 80%, seen on the network: pictures fill the package | yes, played live |
| DOOM, `PATCHED=1 CODEC=4` | not known | not known | 100%, seen on the network | yes |
| DOOM, `PATCHED=1 VIDEO=@15` | 7.3 M | 46% | not known | yes |
| Quake | 125.1 M | 2% | 18% | no: its data is one file of 18.7 MB |
| Quake, `PATCHED=1` | 108.5 M | 3% | 21% | no |

| Program | What it shows | Seen on the network |
|---|---|---|
| Zork I | A text adventure, one package for each command. `save` works | yes, played live |
| Lua | Any script, or a prompt to type in | yes, both |
| SQLite | A database made, filled and queried in one package | yes |
| ripgrep | Rust, with threads and its own C allocator, over a directory | yes |
| JavaScript | Scripts with files, timers and their own modules, in one package and in several | yes |
| Elixir | Processes, a GenServer, and a tour of the language that went on for five packages | yes |
| Go | Goroutines, files and a timer, built with TinyGo, through WebAssembly | yes |
| LevelDB | C++, CMake, threads and files, with its own test | yes |

LevelDB is also how the drivers were tried. Of its 30 test programs, unchanged, 27 pass whole on this machine
(five of them only with `--no-limits`, because they need more than 11.8 MB). The other three have tests that need another
process, spin waiting for a thread, or wait for a time to pass.

### JavaScript

`bin/jam-js` runs a script with the QuickJS-ng 0.18.0 engine, with no change to its source:

```sh
bin/jam-js FILE.js ARGS...                              # on this machine, and says what it costs
bin/jam-js --with lib --with data.json FILE.js          # with other files that it needs
bin/jam-js --network FILE.js ARGS...                    # on the local network
make -C ports/javascript run SCRIPT=repl.js             # a prompt
JAM_RUN="--packages" bin/jam-js FILE.js                 # with more options of jam-run
```

The options go before the file: what comes after it is for the script. It sees only the files that you name, side by side in `/`.
**On a network they become public**: do not send a directory with passwords or keys.

| | |
|---|---|
| **Language** | All of modern JavaScript: classes, modules, `async`, generators, `BigInt`. No `Intl` |
| **From Node.js** | `require`, also of files in `node_modules`, and `module.exports`. The modules `fs` (only the `Sync` functions), `path`, `process` and `util.inspect`. `setTimeout`, `setInterval`, `console` |
| **From the engine** | [`std` and `os`](https://quickjs-ng.github.io/quickjs/stdlib): files, directories, workers |
| **Not there** | The network, `fetch`, other processes, `Buffer`, `URL`, `TextEncoder`, the DOM, TypeScript. `import` finds files and the modules above, but not packages by their name |

The part of Node.js is in [`_jam.js`](../ports/javascript/files/_jam.js), a file of this kit. It is small, so a package written for Node.js
often needs something else. A bundler can put a program with its packages in one file.

A small script takes 70 to 100 million gas, a tenth of a package. `fib(25)` takes about 800 million, with its start: the engine is an interpreter, inside the
PVM. A longer script goes on in the next package, with all its state. Without memory it ends with `out of memory`.

Of 92 test scripts of the engine, 91 do here the same as on a Mac. The other one opens processes. To repeat the basic checks,
run `tests/javascript.sh`.

### Elixir

`bin/jam-elixir` runs an Elixir program on [AtomVM](https://github.com/atomvm/AtomVM) 0.7.0-beta.0, a small virtual machine for Erlang
and Elixir, with no change to its source. The modules of the standard library come from the Elixir on your machine. It was tested
with Elixir 1.17 on OTP 26, 1.19 on OTP 28 and 1.20 on OTP 27.

```sh
bin/jam-elixir FILE.ex ARGS...                          # on this machine, and says what it costs
bin/jam-elixir --with lib --with data.txt FILE.ex       # with its other modules, and files that it reads
bin/jam-elixir --network FILE.ex ARGS...                # on the local network
```

It starts with `main(args)` of the first module in `FILE.ex` that has it, or else with `start()`. The `.ex` files in `--with` are
compiled with it. An error prints as in `elixir`, with the file and the line, and the program ends with code 1.

| | |
|---|---|
| **Works** | The language, processes with links and monitors, `GenServer`, `Agent`, `Task`, ETS, `Enum`, `Stream`, `String` with Unicode, maps, structs, protocols, exceptions, `File`, `System.argv()`, `JSON` (Elixir 1.18 or later) |
| **Does not** | Integers of more than 256 bits (`:overflow`), `Regex`, `:crypto`, random numbers without a seed (`Enum.random`), `Float.round` before Elixir 1.20, the network, other programs, distribution, new code while it runs |

Of the 72 checks of [`tests/elixir/tour.ex`](../tests/elixir/tour.ex), 68 print the same here as on the BEAM, with Elixir 1.20. The other
four are in the second line of the table. AtomVM lacks parts of OTP that Elixir uses, and [`drivers/elixir`](../drivers/elixir) adds them: `File` on
AtomVM's files, `gen:start` for `GenServer`, `persistent_term` and some others.

The work costs about 100 times what it costs in C, and a little more than in JavaScript. AtomVM decodes each instruction of the BEAM
file each time it runs it, so that it needs little memory:

| | C | JavaScript | Elixir |
|---|---|---|---|
| Hello | 8 thousand | 74 million | 18 million |
| `fib(25)`, recursive | 11 million | 793 million | 1,203 million |
| Squares of 1 to 100,000: map, filter and sum | 9.7 million | 1,711 million | 2,804 million |

The program runs in a process whose heap grows as on the BEAM. With AtomVM's default, the heap grows a few words at a time and
collects garbage every few allocations: a recursion 50,000 deep took 39 billion gas, and 0.4 billion like this. Processes that you
start get AtomVM's default. Give one that builds large data the same heap with
`:erlang.spawn_opt(fun, [{:atomvm_heap_growth, :fibonacci}])`.

To repeat the checks, run `tests/elixir.sh`.

### Go and WebAssembly

`bin/jam-wasm` runs a program for WebAssembly with WASI (preview 1). [wasm2c](https://github.com/WebAssembly/wabt) 1.0.42 translates
it to C, and the kit builds that as any other program, once: the result stays in `build/wasm`. `bin/jam-go` builds a Go program for
it with [TinyGo](https://tinygo.org), or with Go's own compiler with `--gc`.

```sh
bin/jam-go FILE.go|DIRECTORY ARGS...           # on this machine, and says what it costs
bin/jam-go --with data.txt FILE.go             # with files that it reads
bin/jam-go --network FILE.go ARGS...           # on the local network
bin/jam-go --gc FILE.go                        # with Go's compiler: its whole library, at more gas
bin/jam-wasm FILE.wasm ARGS...                 # any program for wasm32-wasi
```

| | |
|---|---|
| **Works** | Of WASI: arguments, the environment, clocks, random numbers (the same in every run), files and directories in `/`, sleeping. Of Go: goroutines, channels, mutexes, `select` with timers, maps, generics, `defer` and `recover`, `math/big`, `encoding/json`, `regexp`, `crypto/sha256`, `os` files |
| **Does not** | The network, other processes, imports from outside WASI (`jam-wasm` refuses them). With TinyGo, `int` has 32 bits. With `--gc`, a program as large as the tour (5.7 MB of WebAssembly) does not link: `jam-link` stops with `the code layout did not reach a steady state` |

The 38 checks of [`tests/go/tour.go`](../tests/go/tour.go) print on the PVM what TinyGo prints on this machine. A panic prints its message
and ends the program. The WASI of the kit is in [`drivers/wasm`](../drivers/wasm), and so is how wasm2c is set up for the PVM: memory
from `malloc` with a check of the bounds of each access, and no count of the depth of each call, which made calls 4 times as expensive.

What it costs depends on the compiler that made the WebAssembly, not on the way to the PVM:

| | Gas | Against C |
|---|---|---|
| `fib(27)` in C | 28.9 million | 1 |
| The same C, through WebAssembly | 29.1 million | 1.01 |
| Sorting 100,000 numbers in C, through WebAssembly | 350 million, against 213 | 1.6, from the bounds checks |
| `fib(27)` in Go, with TinyGo | 39.7 million, and 1.2 to start | 1.4 |
| `fib(27)` in Go, with `--gc` | 455 million, and 10.5 to start | 16 |

Go's compiler keeps its own stack in memory, to be able to stop any goroutine, and its programs are larger: its `.corevm` of the demo is 5.3 MB, and
1.0 MB with TinyGo (the network takes files of 6 MB at most). Its build takes about 40 seconds, TinyGo's a few.

To repeat the checks, run `tests/go.sh`, with TinyGo and Go 1.21 or later.

### Rust

`bin/jam-cargo` is cargo with another target. Every option is cargo's own:

| Command | What it does |
|---|---|
| `jam-cargo run --release -- ARGS` | Builds the program, runs it here and says what it costs |
| `jam-cargo profile -- ARGS` | Says which functions the gas goes to or, after a crash, where it was |
| `jam-cargo test --release` | Runs the program's own tests on the PVM |
| `jam-cargo build --release` | Makes a `.corevm` file for each program |
| `jam-cargo deploy --release -- ARGS` | Runs it on the local network and prints its output |

`JAM_ROOT=files jam-cargo run --release` gives the program a directory as its disk. `JAM_STACK` and `JAM_HEAP` change its memory, in bytes.

| | |
|---|---|
| **Works** | The standard library: collections, files, time, threads, mutexes, channels. Packages with C code, if their build asks for nothing that is not here |
| **Does not** | The network and other processes, which give a normal error. `catch_unwind`: a panic ends the program, after its message with the file and line |
| **Without memory** | `memory allocation of N bytes failed`, and the program ends |

Always use `--release`. A small program costs less than 1 million gas, a thousandth of a package. ripgrep takes 15 million to search a few
files. Ten searches in 916 KB of source gave the same results as ripgrep on a Mac, with the same options.

It was tested with Rust 1.97.1. The standard library is built from its source with options of cargo that are not stable, so a future
version may need a change here. [`ports/ripgrep`](../ports/ripgrep/Makefile) is an example of a port, and `tests/rust.sh` repeats the checks.

### See what a program prints, without the monitor

`bin/jam-net deploy` and `make deploy` show a `Service id`. This follows the output of any program in the terminal:

```sh
bin/jam-deploy FILE.corevm --root DIR -- NAME ARGS...    # both steps in one
bin/jam-output SERVICE               # until the program ends or waits for input
bin/jam-output SERVICE --so-far      # only what there is
```

It prints what the chain accepted, first the normal output of each package and then its errors. A program that ends with an error makes
the command do the same. It works with the network of `bin/jam-net`, as it finds the packages in the logs of the nodes.

## 11. Limits

- **Files on a Jamixir node: 6 MB each, the program included.** A larger one breaks the connection: `restart required`. A program with 533
  files was not deployed either: put many small files in a few large ones. Quake runs only on your machine: its data is one file of
  18.7 MB, and it cannot be cut in pieces, because the shareware engine refuses a changed `pak0.pak` and its licence forbids changing it.
- **Memory: 11.8 MB in use at most.** 3030 pages of 4 KB worked on the network, 3072 did not.
- **Threads take turns.** A thread that spins until another one does something, without any call, never lets
  it run. Clock reads advance virtual time. Repeated reads eventually yield, and when all threads wait the scheduler advances to the next wakeup.
- **Files that a program writes** live in its memory and go with it.
- **Every run is the same**: the date, the time and the "random" numbers too.
- **`long double` is a `double`**, as on a Mac.

See [review results and remaining limitations](known-issues.md) for the regression checks and compatibility details.

## 12. What is missing

- The keyboard straight from the monitor's picture: today it only sends text.
- Files that stay after the program ends.
- MIDI music.
- The `unlikely` hint from C, which would make rare branches cheaper.
- Deploying the programs of `bin/jam-js`, `bin/jam-elixir` and `bin/jam-go` on [another network](#any-network): they make the
  files that a program sees in a temporary directory, for the network of `bin/jam-net`.
