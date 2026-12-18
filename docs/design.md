# How it works, and why it is like this

For who wants to change the kit. To use it, read the [guide](guide.md).

## Where things happen

A program compiled for Linux asks the system for everything through a few dozen **system calls**. The kit answers them
inside the program itself, so the program does not change:

```
 your program ── SDL2 ──┐
      │                 │ drivers/sdl2: pictures, sound and keys
      ▼                 ▼
 musl (libc) ──▶ jam_syscall, in drivers/jam ──▶ CoreVM, on the network
                 clock, files, threads,          or jam-run, on your machine
                 console, video, audio
```

Read in this order: `port.mk` and `ports/lua/Makefile`, then `syscall.c`, `clock.c`, `console.c`, `files.c` and
`threads.c` in `drivers/jam`, then `tools/jam-link` and `tools/jam-run` (`network.rs` has the cost model).

## Decisions

| Decision | Reason |
|---|---|
| Run on CoreVM, an existing JAM service | It already keeps memory between packages and has a monitor. The price: a new version of it can change costs and limits |
| Answer the system calls below libc, and not change each program | One place serves every program. musl needs a patch of 70 lines |
| A virtual clock | All validators must see the same time |
| Written files stay in memory | CoreVM's files are read-only |
| Rust uses its standard library for Linux with musl | It asks libc for everything, and libc asks the drivers: nothing in it had to change |
| `HEAP` is optional | A program may ask for much memory and use little of it, which costs nothing |
| Threads take turns, below musl's own pthreads | The PVM runs one thing at a time |
| Our own floating point and `memcpy` | The PVM has no floating point. The usual versions cost about three times more |
| `long double` is a `double` | With 16 bytes, `printf("%Lf")` crashed: this ABI aligns the stack to 8 |
| A C++ `throw` ends the program | Nothing in the PVM program can unwind the stack yet |
| Our own `jam-link` | The linker library refuses loads from address 0, weak symbols and cycle counters, which normal programs have |
| `jam-run` loads its PVM when it starts, through JIP-9 | By default it is that of a Jamixir node, so gas is the same. Any other can take its place |
| Elixir runs on AtomVM, with the standard library of the Elixir on your machine | A small VM in C that builds unchanged, and Elixir's own modules behave as on the BEAM. The price: an interpreter, about 100 times the gas of C |
| WebAssembly becomes C with wasm2c, not an interpreter | Compiled, it costs 1 to 1.6 times C. Each memory access checks its bounds, and the depth of calls is not counted: a stack overflow ends the program |

## To change it

- After a change in `drivers/jam`, run `toolchain/setup.sh drivers`; in `drivers/sdl2`, `toolchain/setup.sh sdl2`; in `drivers/cxx`,
  `toolchain/setup.sh cxx`; in `drivers/wasm`, `toolchain/setup.sh wasm`. `bin/jam-elixir` rebuilds what changes in `drivers/elixir`.
  After a change in `tools/`, `toolchain/setup.sh tools`.
- `tests/run.sh` has to pass, and the test of the language that you changed: `tests/javascript.sh`, `tests/rust.sh`,
  `tests/elixir.sh` or `tests/go.sh`. They compare what each test prints in the PVM and on your machine. A bug that is fixed gets a
  small program in `tests/known-issues` and a line in `tests/regressions.sh`.
- **Clean room.** The PVM behind this kit belongs to an independent JAM implementation. Do not copy code here from another
  implementation of JAM or of its PVM.
