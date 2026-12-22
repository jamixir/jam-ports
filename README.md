# jam-ports

**Bring a program that already exists, change as little as possible, and run it on [JAM](https://graypaper.com).**

jam-ports is a toolkit for C, C++, Rust, Go, JavaScript and Elixir. It has a compiler, the languages' libraries, SDL2, and drivers that give a program what
it expects to find in an operating system: files, a clock, threads, a screen, sound and a keyboard. It also runs the result on
your machine, with no network, and says what it would cost on one.

| Game Boy | Tyrian | DOOM |
|:---:|:---:|:---:|
| ![A cat floats away with a balloon, and a girl is left on the ground](docs/img/gameboy.gif) | ![A spaceship shoots at enemies over ice and rock](docs/img/tyrian.gif) | ![A monster attacks in a dark corridor](docs/img/doom.gif) |
| An emulator, playing Tobu Tobu Girl | The shooter from 1995 | Its own demo, from 1993 |

*Recorded by the kit with `make video`, from source code that was not changed to run here. The recordings are at normal speed. On a
test network, with 1 billion gas in each package, games run at [2% to 33% of it](docs/guide.md#10-what-runs-today).*

## What works today

| | |
|---|---|
| **Your machine** | macOS on Apple silicon, or Linux on x86-64: tested on Ubuntu 24.04 and Arch |
| **Languages** | C, C++, [Rust](docs/guide.md#rust), [Go](docs/guide.md#go-and-webassembly) and [Elixir](docs/guide.md#elixir), and scripts in [JavaScript](docs/guide.md#javascript) and Lua. Programs for [WebAssembly](docs/guide.md#go-and-webassembly) with WASI |
| **Programs** | For the terminal, or with SDL2 |
| **Not possible** | Network connections, other processes, OpenGL, more than 11.8 MB of memory in use. A C++ `throw` ends the program |

The project is young: expect changes. [Will my program work?](docs/guide.md#3-will-my-program-work) has the details.

## Install

You need about 4 GB of disk, and:

- the tools of your system:
  - macOS: `xcode-select --install` and `brew install cmake`
  - Ubuntu or Debian: `sudo apt install build-essential cmake curl git patch python3 unzip xz-utils`
  - Arch: `sudo pacman -S --needed base-devel cmake curl git python unzip xz`
- [Rust, with rustup](https://rustup.rs), and its source: `rustup component add rust-src`
- optional: `ffmpeg` to record videos, Python 3 for `--network` and some tests, [Elixir](https://elixir-lang.org/install.html)
  for `bin/jam-elixir` (on Linux, `gperf` too), and [TinyGo](https://tinygo.org/getting-started/install) for `bin/jam-go`

```sh
git clone https://github.com/jamixir/jam-ports.git    # to a path without spaces
cd jam-ports
toolchain/setup.sh
```

Setup downloads and builds everything inside this directory, in about 12 minutes on a Mac, half of them to download
1.6 GB. On Linux it is 2.2 GB, and less than two minutes after the download on a fast machine. Nothing is installed in the system. If it stops,
run it again: it goes on from where it was. Run it again after a `git pull` too.

## Run your first program

```sh
export PATH="$PWD/sysroot/bin:$PATH"

cat >hello.c <<'END'
#include <stdio.h>
int main(int argc, char **argv) {
	printf("Hello from the PVM, %s\n", argc > 1 ? argv[1] : "world");
}
END

jam-cc -O2 hello.c -o hello.elf          # compile it
jam-link hello.elf -o hello.corevm       # make it a program for JAM
jam-run hello.corevm hello JAM           # run it here. The first argument is the program's own name
```

```
Hello from the PVM, JAM

--- exited with code 0
gas      15,024 in 0.0 s on this machine
network  1 package(s) of 1,000,000,000 gas
```

`jam-c++` does the same for C++. `jam-run --help` shows how to give a program files, keys and environment variables.

## Run a JavaScript file

```sh
cat >hello.js <<'END'
const fs = require("fs");
fs.writeFileSync("note.txt", "2^256 = " + 2n ** 256n);
setTimeout(() => console.log(fs.readFileSync("note.txt", "utf8"), process.argv.slice(2)), 100);
END

bin/jam-js hello.js one two                  # on the PVM of this machine
bin/jam-js --network hello.js one two        # on the JAM network that bin/jam-net up started
```

```
2^256 = 115792089237316195423570985008687907853269984665640564039457584007913129639936 [ 'one', 'two' ]
```

With `--network` the text comes from the work packages that the chain accepted, in a minute or two. `--with PATH` adds other files
and directories that the script needs. [What a script can use](docs/guide.md#javascript).

## Run an Elixir program

With [Elixir](https://elixir-lang.org/install.html) on your machine:

```sh
cat >hello.ex <<'END'
defmodule Hello do
  def main(args) do
    parent = self()
    spawn(fn -> send(parent, {:hi, Integer.pow(2, 200)}) end)
    receive do
      {:hi, n} -> IO.puts("2^200 = #{n}, from another process. Arguments: #{inspect(args)}")
    end
  end
end
END

bin/jam-elixir hello.ex one two                  # on the PVM of this machine
bin/jam-elixir --network hello.ex one two        # on the JAM network that bin/jam-net up started
```

```
2^200 = 1606938044258990275541962092341162602522202993782792835301376, from another process. Arguments: ["one", "two"]
```

It runs on [AtomVM](https://github.com/atomvm/AtomVM), with the standard library of your Elixir. [What works](docs/guide.md#elixir).

## Run a Go program

With [TinyGo](https://tinygo.org/getting-started/install) on your machine:

```sh
bin/jam-go ports/go/demo.go one two              # on the PVM of this machine
bin/jam-go --network ports/go/demo.go one two    # on the JAM network that bin/jam-net up started
```

```
Hello from Go, inside the PVM. Arguments: [one two]
10 goroutines sent their squares, which add up to 385
10 different words, "the" 3 times, first "and"
the file says: written by Go, inside the PVM
slept 250ms
```

TinyGo makes WebAssembly, and `bin/jam-wasm` runs any program for WebAssembly with WASI, from Go or another language.
[What works](docs/guide.md#go-and-webassembly).

## Run a Rust program

In the directory of a program, with its `Cargo.toml`, use `jam-cargo` in place of `cargo`:

```sh
/path/to/jam-ports/bin/jam-cargo run --release -- ARGS       # on the PVM of this machine
/path/to/jam-ports/bin/jam-cargo test --release              # its own tests, on the PVM
/path/to/jam-ports/bin/jam-cargo deploy --release -- ARGS    # on the JAM network that bin/jam-net up started
```

It is the Rust that you know, with the standard library and the packages of crates.io. [What works](docs/guide.md#rust).

## Examples

| Command | What it is |
|---|---|
| `make -C ports/zork run` | Zork, a text adventure. Type `open mailbox`, then `read leaflet` |
| `make -C ports/javascript run` | JavaScript, with the QuickJS-ng engine |
| `bin/jam-elixir ports/elixir/demo.ex` | Elixir, with processes and a GenServer, on the AtomVM virtual machine |
| `bin/jam-go ports/go/demo.go` | Go, with goroutines, files and a timer, through WebAssembly |
| `make -C ports/ripgrep run` | ripgrep, in Rust, searches a directory with several threads |
| `make -C ports/lua run` | The Lua interpreter, with a script |
| `make -C ports/sqlite run` | SQLite makes a database and queries it |
| `make -C ports/leveldb run` | LevelDB, in C++ and with CMake. It runs its own test and ends with `PASS` |
| `make -C ports/gameboy video` | A Game Boy emulator. Makes `build/gameboy/video.mp4` |
| `make -C ports/tyrian video` | Tyrian, a shooter from 1995 |
| `make -C ports/doom video` | DOOM. Its data comes in the [CoreVM 0.2.0 release](https://github.com/paritytech/polkajam-releases/releases/tag/v0.2.0): unpack it and add `JAM_TOOLS=/path/to/release` |
| `make -C ports/quake video` | Quake, from 1996, without sound. The first time, it downloads the shareware episode |
| `make -C ports/bitcoin run` | A [Bitcoin node](ports/bitcoin/README.md) that validates historical blocks, offline |

Zork goes like this:

```
West of House
You are standing in an open field west of a white house, with a boarded front door.
There is a small mailbox here.

>open mailbox
Opening the small mailbox reveals a leaflet.
```

All but Bitcoin are built from the original source, with no change. For Elixir, the kit adds a few functions to AtomVM's
library in Erlang, in `drivers/elixir`.

To watch Game Boy on [six local JAM validators](docs/guide.md#6-a-jam-network-on-your-machine),
run `tests/network.sh --watch gameboy` with the network stopped. Open the [monitor](http://127.0.0.1:4173),
select the VM and press **Ctrl+C** in the terminal when you finish. The [safety limits](docs/node-tests.md#resource-controls-and-recovery) still apply.

## Port your own program

A port is a `Makefile` that says where the source is and how it is built. It can live in your own repository:

```make
NAME    = lua
VERSION = 5.4.9
LICENSE = MIT
AUTHOR  = Lua.org, PUC-Rio
GIT     = https://github.com/lua/lua
REV     = 312b9efaa1061c2c4cad08554dbc1351c3270eef
BUILD   = make $(TOOLS) AR="jam-ar rc" CFLAGS="-O2 -flto" MYLDFLAGS= MYLIBS= lua
BINARY  = lua
ROOT    = files
ARGS    = demo.lua

include /path/to/jam-ports/port.mk
```

`BUILD` is the program's own build command, with another compiler. `ROOT` is the directory it sees as its disk. Without `GIT`,
the source is the directory of the `Makefile`.

| Command | What it does |
|---|---|
| `make run` | Runs it and shows gas, memory and how fast it would be on a network |
| `make video` | The same, and records picture and sound |
| `make profile` | Shows which functions spend the gas or, after a crash, where it was |
| `make tune` | Tries compiler options and shows which one gives more frames |
| `make deploy` | Runs it on a [local JAM network](docs/guide.md#6-a-jam-network-on-your-machine) |

The [guide](docs/guide.md) goes step by step, with what to do when a program is too expensive or does not work.

## On a JAM network

![DOOM, played live in the CoreVM monitor](docs/img/doom-live.png)

*DOOM, played live on a network of six Jamixir nodes. Keys go in, and pictures and sound come out, through a web page.*

The file `build/NAME/NAME.corevm` runs on any JAM network with CoreVM:
[how to deploy it](docs/guide.md#6-a-jam-network-on-your-machine).

## Run on your own PVM

`jam-run` uses the PVM of a Jamixir node, which comes as a binary library, for [macOS](https://github.com/jamixir/jamixir-releases/releases/tag/jamixir-pvm-0.1.0)
and for [Linux](https://github.com/jamixir/jamixir-releases/releases/tag/jamixir-pvm-0.2.0). Setup installs it, and there is nothing to
compile. The one for Linux compiles each program to native code: 20 seconds of DOOM take 0.8 s, against 27.6 s with an interpreter on
the same machine. Both count the same gas.

If your team has a PVM with the C interface of [JIP-9](https://github.com/polkadot-fellows/JIPs/pull/31), use it instead.
There is nothing to rebuild:

```sh
export JAM_PVM=/path/to/libmy_pvm.dylib     # .so on Linux, or https://github.com/OWNER/REPO/releases/download/TAG/FILE
jam-run --check-pvm                         # says if it implements JIP-9 and, if not, what is wrong
make -C ports/zork run
tests/run.sh                                # compares what programs print on your PVM and on your machine
```

[More about this](docs/guide.md#9-run-on-your-own-pvm).

## Read more

- [Guide](docs/guide.md): port a program, make it cheaper, find problems, deploy it
- [How it works, and why](docs/design.md): for who wants to change the kit
- [Known issues and limits](docs/known-issues.md)
- [Node tests](docs/node-tests.md): the ports on six nodes, with measurements
- [Course](docs/course.md): the whole subject from zero, for people who come from Java, Ruby or Python

## Help and contributions

Open an [issue](https://github.com/jamixir/jam-ports/issues). For a program that does not work, send its `Makefile` and the
output of `make profile`. Before a pull request, run `tests/run.sh` and the test of the language that you changed
(`tests/javascript.sh`, `tests/rust.sh`, `tests/elixir.sh`, `tests/go.sh`), and read [how to change the kit](docs/design.md#to-change-it).

## Security

- `jam-run` gives a program only the files of its `--root` directory, read-only, and writes only in its `--out` directory. Still, try
  programs of people you do not trust on a machine without secrets: no audit finds everything.
- A port's `Makefile` runs commands on your machine, and a library in `JAM_PVM` has all your permissions. Use only those you trust.
- Building a program runs some of its code on your machine: the build scripts and macros of Rust, the macros of Elixir.
  Build only programs that you trust.
- A program's text goes to your terminal as it is, with its control codes.
- `bin/jam-net` is for a [trusted network](docs/guide.md#6-a-jam-network-on-your-machine) only.

To report a vulnerability, use [a private report](https://github.com/jamixir/jam-ports/security/advisories/new), not a public issue.

## Licences

The kit is under the [GNU Affero General Public License, version 3](LICENSE), with [two additional permissions](LICENSE-EXCEPTIONS.md):
programs that you build with it can have any licence, and `jam-run` can be used with a PVM that is not open source.

Programs and libraries that are downloaded keep their own licences. Each `ports/*/*.patch` has the licence of the program it
changes. The kit builds on [polkaports](https://github.com/paritytech/polkaports) (Apache-2.0): setup downloads its musl for CoreVM
and its compiler settings, and `jam-run` uses its `polkakernel` crate. `malloc` is [picoalloc](https://github.com/koute/picoalloc).
`bin/jam-js` puts in each program [QuickJS-ng](https://github.com/quickjs-ng/quickjs) (MIT), and a program from `bin/jam-cargo` the
standard library of Rust (MIT or Apache-2.0). `bin/jam-elixir` puts in each program [AtomVM](https://github.com/atomvm/AtomVM) (Apache-2.0 or LGPL-2.1) and modules of the Elixir and
Erlang/OTP on your machine (Apache-2.0). `bin/jam-wasm` puts in each program the runtime of [wasm2c](https://github.com/WebAssembly/wabt)
(Apache-2.0), which setup downloads. A program from Go keeps the licences of its compiler's library: Go's (BSD-3-Clause), or
TinyGo's with the C library of WASI that it includes.

The pictures show Tobu Tobu Girl, by Tangram Games ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)), Tyrian, and the
shareware episode of DOOM. They belong to their owners. `ports/quake` downloads the shareware episode of Quake, which id Software
lets anyone give away unchanged.
