# Known issues and limits

What was found and fixed in the drivers and tools, with the test that covers it, and what is still limited.
Run `tests/run.sh` from the repository root after installing the toolchain. It runs the original
comparisons, [guest regressions](../tests/regressions.sh), [offline build tests](../tests/build.sh), the
[PVM checks](../tests/pvm.sh) and the [security checks](../tests/security.sh). Each run gets a separate directory under
`build/tests/`. The optional tests, of SQLite, media and each language, are described below.

## Fixed, with a test

| # | Change | Regression coverage |
|---|---|---|
| 1 | In this single-process environment, `F_GETLK` reports `F_UNLCK`. This lets SQLite roll back an interrupted transaction. | `getlk.c`, `tests/sqlite.sh` |
| 2 | Negative offsets return `EINVAL` before pointer arithmetic or a write. | `pwrite_negative.c` |
| 3 | Open readers follow a host file into the writable copy and retain their offsets. | `stale.c` |
| 4 | New files use a separate device number. A copied host file keeps its original identity. | `same_inode.c` |
| 5 | Non-yielding path operations keep large scratch buffers off small thread stacks. | `small_stack.c` checks 8 KiB stacks |
| 6 | The musl cancellation entry point accepts the extra flag argument. A cancellation can interrupt a sleeping thread at a cancellation point. | `cancel1.c`, `signals.c` |
| 7 | Record the clear-on-exit address for the initial thread so other threads can finish after `pthread_exit`. | `main_exits.c` |
| 8 | Downloads pass a checksum before replacement. Source extraction and patching complete in a staging directory before the ready marker becomes visible. | `tests/build.sh` retries rejected checksums and broken patches twice |
| 9 | Revisions, source archive identity and patch contents select the source tree. Local source contents and the expanded build recipe invalidate the executable. | `tests/build.sh` switches patches and source types, checks rapid edits in release and debug builds and tests invalid revisions in a Git checkout |
| 10 | The runner releases only mapped intersections, keeps surviving pages, protects the stack and checks address arithmetic. | `twice.c`, `trim.c`, `heap_end.c`, `mmap1.c` and the Rust unmap test |
| 11 | A guest exit code is returned to the caller. A requested gas or time stop remains successful and has a distinct log message. | `exit.c` returns 3 and the harness requires 3 |

## Other changes

- **Filesystem.** Validate intermediate directories, trailing slashes, name lengths, null paths, access modes and seek operations.
  Directory enumeration handles copied host files, deleted names and seek cookies. Numbers made by `dup` share one open file. `copy_file_range` and `sendfile` copy between files.
  The host rejects a listing that does not fit in the buffer: the driver reads the whole directory and serves it in parts.
- **Pipes.** `pipe` and stream `socketpair` work between threads, and with `poll` and `select`. There is no `SIGPIPE`.
- **Memory.** `getrlimit` and `pthread_getattr_np` report the stack that `jam-link` was given. `JAM_HEAP` makes `malloc` fail at a limit.
- **Console and threads.** Nonblocking reads, terminal control characters, poll/select waits and invalid descriptors have regression checks.
  Sleep durations are validated and saturated. Robust mutex recovery works. Ordinary signal handlers, per-thread masks,
  pending signals, `raise`, self-directed `kill` and cooperative `pthread_kill` are supported.
- **Input and video.** An oversized keyboard message is consumed and skipped so later keys get through. Key parsing no longer
  interferes with the program's `strtok`. Video resets its palette on format or mode changes and flushes the last kept picture.
  SDL snapshots presented frames, preserves ADD and MOD blending, respects smaller viewports and reads the current pixels.
  The device enforces the sound rate limit for legacy and current audio entry points.
- **C++ and linking.** Successful promises and packaged tasks link. The linker handles atomic accesses through zero,
  preserves explicit trap instructions, limits counter substitutions to reads and bounds-checks weak relocation writes.
- **Runner.** Input can contain non-UTF-8 bytes. Impossible buffer ranges fail before copying. The runner handles input without
  package limits, avoids trailing empty packages, rejects oversized exports and accounts for released pages and peak use.
  Profiles report the failing source line. MP4 recording preserves the timeline across video mode changes, pads odd dimensions
  and delays sound that starts after the picture.
- **Build.** Compiler wrappers can find `stdatomic.h`. The setup uses pinned LLVM checksums and allocator commit,
  handles GNU and BSD tar, tracks extracted library versions and passes file lists to parallel compilation with NUL separators.
  Port-specific make arguments stay out of upstream builds. Tuning reports failures and requires frame counts.

## Optional local checks

```sh
(cd tools && cargo test --locked --release)
make -C ports/sqlite
tests/sqlite.sh       # Python 3 with sqlite3
tests/media.sh        # Python 3, ffmpeg and ffprobe
tests/rust.sh         # bin/jam-cargo and ripgrep, compared with this machine
tests/javascript.sh   # the engine, bin/jam-js and the engine's own tests
tests/elixir.sh       # bin/jam-elixir and a tour of Elixir, compared with the BEAM; needs Elixir
tests/go.sh           # bin/jam-go, bin/jam-wasm and a tour of Go, compared with this machine; needs TinyGo and Go 1.21+
```

The SQLite fixture exits partway through an update after verifying that uncommitted changes reached disk.
The guest must recover all 128 original rows, pass the integrity check and leave both host files unchanged.
The recording tests decode the MP4s and check colors, frame integrity, timing and dimensions.

## Still limited or unverified

- **Network memory.** Six nodes with a video program can exhaust the memory of a machine. `bin/jam-net` uses a smaller cache,
  temporary databases and [limits](node-tests.md#resource-controls-and-recovery) that it samples, so brief overshoots are possible.
- **Platform.** The installation and tests ran on macOS arm64. Linux x86-64
  and checkout paths containing spaces remain unverified. Use a checkout path without spaces for GNU make.
- **Compatibility.** Threads must yield. A program with no runnable threads and no future wakeup can report deadlock.
  Signals are cooperative. External signals, timers, alternate signal stacks, `SA_SIGINFO` handlers and asynchronous
  cancellation are outside the emulation. Unhandled terminating signals trap. No stack unwinding or C++ exception objects.
- **Storage.** Guest writes last for one run. Permissions and timestamps are approximate. There is no general support
  for links, directory renames, duplicates of the console, fixed mappings or writable shared file mappings.
  Recording cannot switch audio formats once samples have been written.
- **Model.** The cost constants are empirical for CoreVM 0.2.0. The five-billion-gas setting and the complete
  tuning sweeps are local predictions. Live runs use the release’s one-billion-gas budget. The complete upstream LevelDB suite has
  known process and scheduling limitations. Of its 30 test programs, 27 pass whole in `jam-run`.
- **Languages.** Elixir on AtomVM has no integers of more than 256 bits, no `Regex` and no `:crypto`. A Go program built with
  `bin/jam-go --gc` as large as `tests/go/tour.go` does not link: `jam-link` stops with `the code layout did not reach a steady
  state`. TinyGo builds it. See [the guide](guide.md#10-what-runs-today) for each language.
