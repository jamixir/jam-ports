# Course: from a C program to JAM, starting from zero

Outline for the English course and its speaker notes. The measurements in Module 8 are from before the last driver fixes. See the [guide](guide.md#10-what-runs-today) for the latest local comparisons.

**Teaching notes**
- The audience is a developer who comes from Java, Ruby and Python. They know nothing of C, C++, compilers or
  operating systems, and little of JAM. They want to understand every part of this project.
- Each `###` is one slide. **Show** is the figure or code to draw. **Say** goes in the speaker notes.
- Keep the order: each module only uses words that were already explained. Keep the numbers as they are: they were
  measured, unless the slide says otherwise.
- Pictures that exist: `docs/img/doom-live.png`, `docs/img/monitor.png`.
- 113 slides. Modules 1–4 cover the foundations. Modules 5–8 explain the ports and run them on JAM.
  Module 9 brings other languages. Modules 10–13 cover tests, exercises and review.
- For the hands-on session, prepare the [six-validator lab](guide.md#6-a-jam-network-on-your-machine)
  and build the ports before class. Use separate sessions for the databases, consoles and each game.
  The lab stops after 15 minutes by default.
- The [network results](node-tests.md) come from six Jamixir validators on one development machine.
  Slides 7.20–7.22 explain how to use an existing compatible network. The class measurements come from the lab.

---

## Module 0. Where we are going

### 0.1 The whole course in one sentence
- We take a program written in C, such as DOOM from 1993, and run it on a blockchain computer, without changing its code
- To do that, we have to give it everything it thinks it has: a clock, a screen, files, a keyboard
- **Show:** `docs/img/doom-live.png`

### 0.2 One program can run in two places
- **Show** where the paths diverge after linking.
```text
C source → RISC-V program → .corevm file
                              ├─ jam-run → standalone PVM → terminal or MP4
                              └─ jamt → CoreVM service on JAM → monitor
```
- **Say** that both paths can run on one laptop. Only the second involves validators agreeing on service state.
- Modules 1–6 explain the program. Module 7 runs it both ways. Modules 8–13 cover cost, other languages, tests and practice.

### 0.3 What you’ll be able to do
- Explain how DOOM runs on JAM and trace a call through `drivers/jam`.
- Port a small program and test its output in a standalone PVM. Estimate what it will cost on JAM.
- Deploy the same guest, inspect its output and check what the validators finalized.
- Run programs in Rust, Go, JavaScript and Elixir, and say why some cost a hundred times as much as others.
- **Ask** what a screenshot proves. Return to this question in Module 10.

---

## Module 1. C for people who come from Java, Ruby and Python

### 1.1 What you are used to
- Java: `javac` makes bytecode, and the JVM runs it
- Ruby and Python: an interpreter reads the code and runs it
- In both, a big program sits between your code and the processor: it manages memory, threads, files, exceptions
- In C there is nobody in the middle: the compiler makes instructions of the processor

### 1.2 The same idea, side by side
- **Show:**

| | Java | Python, Ruby | C |
|---|---|---|---|
| What runs | bytecode, in the JVM | source, in an interpreter | machine instructions, directly |
| Memory | garbage collector | garbage collector | you ask and you give back |
| Index out of range | exception | exception | anything can happen |
| Standard library | large | large | small |
| One file works on every machine | yes | yes | no, one build per processor |

### 1.3 Memory is one long row of boxes
- Each box holds one byte and has a number: its **address**
- A variable is a name for some of those boxes
- An `int` takes 4 boxes
- **Show:** a strip of boxes with addresses, an `int` covering four of them

### 1.4 Pointers
- A pointer is a variable that holds an address
- In Java, Ruby and Python, every object variable is already a hidden pointer
- C lets you see the address and do arithmetic with it
- `NULL` is address 0, "points nowhere". Using it is the `NullPointerException` of C, but without the exception: the program dies
- **Show:**
```c
int age = 30;
int *p = &age;   // & = "the address of"
*p = 31;         // * = "what is at that address"; now age is 31
```

### 1.5 An array is an address and nothing more
- `int v[10]` is ten `int`s in a row. It does not know its own size
- `v[12]` reads the neighbour's memory, with no error. Many security bugs come from this
- That is why C functions receive the array **and** its size: `sum(v, 10)`

### 1.6 Stack and heap
- **Stack**: local variables. Each function call puts a layer on top, each return takes one off. Fast and small
- **Heap**: memory you ask for with `malloc` and give back with `free`
- Forget `free`: a leak. `free` twice: corruption. The garbage collector did this work for you
- Our programs have a stack of 1 MB by default
- **Show:** a column of memory, stack growing down, heap growing up

### 1.7 What is C++ here?
- C plus classes, templates, destructors, exceptions and a larger library
- A destructor runs by itself when the variable goes out of scope: like Python's `with` or Java's try-with-resources
- In this project it matters because of two things: it needs its own library (libc++), and its exceptions are hard (module 6)

---

## Module 2. From text to a program

### 2.1 Four steps
- **Show:**
```
 .c ──compile──▶ .s (assembly, readable) ──assemble──▶ .o (object) ──link──▶ program
```
- A compiler such as `clang` does it all in one command
- Compare: `.java` → `.class` → `.jar`

### 2.2 A real function and its instructions
- **Show**, side by side (this is the true output of our compiler):
```c
int sum(int *v, int n) {
    int total = 0;
    for (int i = 0; i < n; i++)
        total += v[i];
    return total;
}
```
```asm
sum:    li    a2, 0          # total = 0
        blez  a1, end        # nothing to do if n <= 0
        slli  a1, a1, 2      # n * 4: an int has 4 bytes
        add   a1, a1, a0     # address of the end
loop:   lw    a3, 0(a0)      # load one int from memory
        addi  a0, a0, 4      # go to the next one
        addw  a2, a2, a3     # total += it
        bne   a0, a1, loop   # not at the end yet? again
end:    mv    a0, a2         # the result goes in a0
        ret
```
- **Say:** the compiler threw `i` away. It walks with the address itself, because that is cheaper.

### 2.3 Registers
- A processor has a few boxes of its own, much faster than memory: the registers (`a0`, `a1`, ...)
- It can only do sums with what is in registers: load, compute, store
- The PVM has 13 of them

### 2.4 Kinds of instruction
- Move a value into a register (`li`, `mv`)
- Load from memory and store to memory (`lw`, `sw`)
- Arithmetic and logic (`add`, `slli`)
- Jump, always or under a condition (`bne`, `blez`)
- Ask the outside for something (a call to the host)
- Everything, DOOM included, is made of these five

### 2.5 A processor has a language: the ISA
- ISA: the list of instructions that a processor understands
- Your Mac speaks ARM64, most servers x86-64. A program for one does not run on the other
- **RISC-V** is an open and simple ISA. We use it because the PVM is close to it and compilers already speak it

### 2.6 Cross-compiling
- To build on one machine a program for another kind of machine
- Java developers never do this: the JVM hides the machine
- Our `jam-cc` is the normal `clang` with options that say "for RISC-V, with our library and our drivers"

### 2.7 Libraries and the linker
- `printf` is not in your file. The **linker** finds it in a library and glues it in
- "undefined symbol" is the `NoSuchMethodError` of C, but at build time
- **Static** linking: everything goes inside the program, like a fat jar. On JAM it is always like this

### 2.8 libc: the standard library of C
- `printf`, `fopen`, `malloc`, `strlen`...
- There are several: glibc on Linux, Apple's own, and **musl**, small and simple. We use musl

### 2.9 Make and CMake
- Tools that know which files to compile, and in which order: the Rake, Maven or Gradle of C
- Every program has its own recipe. Our trick: keep the recipe and change only the compiler
- `make CC=jam-cc`

---

## Module 3. What an operating system does for you

### 3.1 A program alone can do very little
- It can do sums and change its own memory. That is all
- To open a file, read the clock, show something: it has to ask the operating system

### 3.2 The system call
- A request with a number and some arguments: "number 63, read, from file 3, 100 bytes, to this address"
- Like an HTTP request to a server called kernel
- **Show:**
```
 your code:  puts("hi")
   └▶ libc:  write(1, "hi\n", 3)
        └▶ system call number 64
             └▶ kernel: puts it on the screen
```
- `File.open`, `System.currentTimeMillis()` and `Time.now` all end here

### 3.3 The idea that makes this project possible
- A C program does not talk to the machine. It talks to libc, and libc makes system calls
- **If we answer the system calls, the program cannot tell the difference**
- It is the same reason why a Java program accepts any JDBC driver
- **Say:** this is the most important slide of the course. Stop here for questions.

### 3.4 File descriptors
- An open file is a number. 0 is the keyboard, 1 the screen, 2 the errors, 3 and up the files you open
- Everything else in this project follows that rule

### 3.5 Processes and threads
- Process: a running program with its own memory
- Thread: one more line of execution inside the same memory
- Normally the system switches between them thousands of times per second

### 3.6 Games: SDL2
- A library for window, picture, sound and keyboard that works the same on Windows, Mac and Linux
- Inside, it has one driver per system
- We wrote one more: the driver for JAM

---

## Module 4. JAM, the necessary minimum

### 4.1 A blockchain, in three bullets
- Many computers that do not trust each other keep the same state
- To agree, they repeat or check each other's work
- So the work must give **exactly the same result** on every machine

### 4.2 What is different in JAM
- JAM: Join-Accumulate Machine
- Most blockchains run everything on all nodes. JAM does heavy work on a few nodes, called a core, and the rest only check
- Heavy part, off the chain: **refine**. Small part, on the chain, by everybody: **accumulate**
- **Show:** a large box "refine, on one core" with an arrow to a small box "accumulate, on all nodes"

### 4.3 The words
- **Slot**: 6 seconds, the beat of the network
- **Core**: a place to do work. The full network has 341; our test network has 2
- **Validator**: a node that takes part. The full network has 1023; our test network has 6
- **Service**: a program that lives on JAM, the "smart contract" of JAM
- **Work package**: a bag of work for one core

### 4.4 The PVM
- The virtual processor of JAM: a JVM much closer to the metal
- 13 registers, 64 bits each. Memory in pages of 4 KB
- No floating point, no clock, no files, no screen
- Addresses below 65,536 always stop the program. That catches `NULL`
- **Say:** source: Gray Paper, `text/pvm.tex`, line 170.

### 4.5 Why nothing from outside
- Two validators that repeat the same run must get the same result
- The real time, real chance and the internet would be different for each one
- So: no clock, no random numbers, no sockets. It is a decision, not something missing

### 4.6 Gas
- Each instruction costs a little. When the gas is over, the program stops
- It protects the network from programs that never end
- It is a **price list, not a stopwatch**: the same run costs the same on any machine
- One package: 1 billion on our test network, 5 billion in the Gray Paper

### 4.7 Feeling the numbers
- Hello, world: 8,180 gas
- One turn of a small loop that adds an `int`: 27 gas
- The same loop with a `double`: 142 gas (no floating point: module 6)
- One picture of the Game Boy: 12.5 million gas
- **Show:** a bar chart with a logarithmic axis

### 4.8 Where results go: segments
- The output of a package leaves in blocks of 4,104 bytes, the segments
- The network stores them in pieces spread over the nodes: data availability
- At most 3,072 per package, about 12 MB

### 4.9 CoreVM: a small operating system on JAM
- A ready-made JAM service. It loads a program and runs it
- It takes pictures, sound and text, and turns them into segments
- It keeps the memory of the program from one package to the next
- We use it as it is. We did not write it, and we treat it as a closed box

### 4.10 Where CoreVM runs on JAM
- **Show** the nested execution on JAM. A Jamixir node runs CoreVM in one PVM. CoreVM runs DOOM in a second PVM.
- In the standalone case, `jam-run` hosts the guest directly and answers its calls without creating a service.
- **Say** that the nested case is like a JVM running JRuby, which in turn executes a Ruby script.

---

## Module 5. How a long program runs in small pieces

### 5.1 The problem
- A game runs for hours. A package ends when its gas is over
- Solution: stop, save everything, go on in the next package

### 5.2 The freeze
- **Show:**
```
 package 1            package 2            package 3
 ┌───────────┐        ┌───────────┐        ┌───────────┐
 │ run ... ■ │──mem──▶│ ■ run ... ■│──mem──▶│ ■ run ...  │
 └───────────┘ +regs  └───────────┘        └───────────┘
```
- What is saved: the memory and the registers. Nothing else exists
- Like closing the lid of a laptop: the program does not notice

### 5.3 Pages: only what changed
- The memory is cut in pages of 4 KB. Only the pages that were used go out
- Each page brought in or sent out costs about 310,000 gas
- So a program that touches memory all over the place is expensive, even if it computes little

### 5.4 The limit of memory
- 3,030 pages, 11.8 MB, worked. 3,072 pages failed
- It is the limit for **all** the memory in use, because it travels with each package

### 5.5 Waiting for the player
- A program that waits for text is put to sleep. It costs nothing until the text comes
- Zork: one package for each command

### 5.6 What is in the bill of a package
- The program itself, the memory, the output, the calls, and a fixed part
- Measured on 288 packages of a network, and put in `tools/jam-run/src/network.rs`
- **Show:** LevelDB as a pie: program 70%, memory 25%, fixed 4%, calls 1%

---

## Module 6. The drivers: giving the program what it expects

### 6.1 One door
- Every system call of musl now arrives in one function: `jam_syscall` (`drivers/jam/syscall.c`)
- It asks in order: is it for the console? for files? for threads? If nobody answers, it goes to CoreVM
- Like a Rack middleware or a chain of servlet filters
- **Show:** the door and the four rooms

### 6.2 Before and after
- DOOM was first ported by hand: about 700 lines, useful for DOOM alone
- Those adaptations became drivers that any program uses
- Today DOOM, Quake, Tyrian and the Game Boy build with a Makefile of 20 to 30 lines each

### 6.3 The clock (`clock.c`)
- JAM has no time, but every game asks "what time is it?"
- The virtual clock advances on reads, sleeps and screen refreshes
- It is `freezegun` in Python or `Timecop` in Ruby, always on
- Detail: a program that asks for the time again and again is waiting. After 64 times, the clock jumps

### 6.4 The files (`files.c`)
- CoreVM only reads files. Programs want to write too
- What is written stays in memory, as a layer on top. Reading looks at the layer first, then at the original
- Like the layers of Docker
- A deleted file leaves a mark, "this one is gone", because the original cannot be touched
- When the program ends, the layer goes too

### 6.5 The threads (`threads.c`)
- The PVM does one thing at a time
- So threads take turns: one runs until it has to wait, then the next
- You know this: Ruby's Fibers, Python's `asyncio`, generators
- The program still uses normal threads (pthreads). Below, they are fibers

### 6.6 Threads: the two traps
- A thread that spins, `while (!ready) {}`, never gives its turn. The program hangs
- When all threads wait, the clock jumps to the nearest wakeup. Repeated clock reads also advance time and eventually yield
- In Java terms: `Thread.yield()` matters here, and busy waiting is fatal

### 6.7 Floating point (`float.c`)
- The PVM only knows integers. `1.5 + 2.25` has to be done by hand, with integers
- A `double` is 64 bits: sign, exponent, mantissa. Like `1.5 × 10³`, but in base 2
- To add: make the exponents equal, add the mantissas, round, fix the exponent
- About 60 lines for what your processor does with one instruction. Ours costs a third of the usual version
- Quake, a 3D game, spends about 40% of its gas here
- **Show:** the three fields of a `double` as a coloured strip

### 6.8 Copying memory (`memory.c`)
- `memcpy` copies blocks and is called all the time
- Gas is charged by block of instructions, so a loop written for that price list is cheaper

### 6.9 The picture (`video.c`)
- What goes out is an image of up to 256 colors: one byte per pixel and a table of colors
- Modern programs use 4 bytes per pixel. The driver converts
- DOOM and Tyrian, from the nineties, already drew in 256 colors. Remember this for module 8

### 6.10 Sound and keys (`audio.c`, `keys.c`)
- Sound is a row of numbers, thousands per second. Fewer per second: cheaper and duller
- There is no keyboard. Keys come as text: `Up:2 Return` holds ↑ for 2 seconds and then presses Enter

### 6.11 SDL2 and C++
- SDL2 is the original. We only added one driver, `drivers/sdl2/SDL_jam.c`
- The C++ library is the original too
- An exception has to undo the calls on the stack, one by one, and the PVM gives no way to do it yet. So a `throw` prints a message and ends the program

### 6.12 What cannot be done
- Sockets: never, because of 4.5
- Other processes, OpenGL, more than 11.8 MB

---

## Module 7. From the standalone PVM to a JAM network

### 7.1 `jam-cc` and `jam-c++`
- `clang` with the right options. They take the place of the compiler in the recipe of any program

### 7.2 `jam-link`
- Translates the RISC-V program to a PVM program
- Also replaces instructions that the PVM does not accept. Example: reading address 0 becomes "stop here", which is what would happen anyway

### 7.3 What does a standalone PVM run measure?
```sh
make -C ports/sqlite run JAM_RUN=--packages
```
- SQLite printed `ok` and used 424,616,175 guest gas in the 17 December 2026 standalone run.
  The `network` line estimated one package. The runner did not submit work to a builder.
- **Say** that gas measures guest execution. The package estimate also models CoreVM overhead.
  Changing `JAM_PVM` selects another local execution library. It does not start validators.

### 7.4 `port.mk` and the ports
- **Show** the whole port of Lua:
```make
NAME   = lua
GIT    = https://github.com/lua/lua
REV    = 312b9efaa1061c2c4cad08554dbc1351c3270eef
BUILD  = make $(TOOLS) ... lua
BINARY = lua
ROOT   = files
ARGS   = demo.lua
include ../../port.mk
```
- Where the code is, how it is built, what to run. The rest is shared

### 7.5 Standalone PVM or live JAM network?
| Question | Standalone PVM | Six-validator JAM network |
|---|---|---|
| What starts? | make run starts jam-run. | make deploy submits the guest to a running network. |
| Who runs it? | A PVM library executes the guest on your machine. | A builder prepares the work. JAM runs it through CoreVM. |
| Where is state? | The local process holds memory until it exits. | CoreVM carries guest state from one package to the next. |
| How do I interact? | Type in the terminal or record a local video. | Choose a VM in the monitor and send signed input. |
| What can I prove? | Guest output, exit status and gas use for this build. | What the service did and which state the validators finalized. |

- **Ask** which path can print `network  1 package(s)` without contacting a node.
- **Say** that the six validators communicate and finalize blocks on an isolated development chain.
  They share one machine and operator, so these runs cannot measure geographic latency or independent operation.

### 7.6 What happens after you type make deploy?
- **Show** jamt submits the guest → Builder prepares work → CoreVM runs the guest → Validators update state → JAM finalizes a block.
- `jamt` sends a request to a node through its remote procedure call interface (RPC). Save the service ID
  and the VM ID. One identifies the CoreVM service, the other selects a guest inside it.
- A builder fetches the program and files, then prepares work packages. A core executes the guest during
  refinement. Validators use the reported results during accumulation and finalize a block.
- **Say** that an ID acknowledges deployment. Check the monitor for output and the chain for finalized state.

### 7.7 Which limits change on deployment?
| Constraint | What you can try locally | What the JAM lab enforces |
|---|---|---|
| Gas | Change the model with the runner’s --refine-gas option. | Each package has 1 billion gas. CoreVM also spends part of it. |
| Memory | Try --no-limits with a gas cap to diagnose a large guest. | 3,030 live pages worked in these tests. A run with 3,072 failed. |
| Output | Inspect pages and output sizes with --packages. | Changed pages and output compete for space in the package. |
| Time | The host can process several modeled slots in seconds. | Slots last six seconds. Input and finality can take several slots. |
| Files and sockets | Test with the files in the port’s root directory. | The guest sees supplied files. It has no direct internet access. |

- **Say** that the local flags change the model. Confirm the guest works under ordinary limits before deploying.
  For a bounded diagnostic run use `make run JAM_RUN="--no-limits --gas 2e9"`.
- About 11.8 MiB of live guest memory fit in this setup. The export limit of 3,072 segments includes
  changed pages, output and overhead. Neither quantity measures the RAM of the validator processes.
- The guest can write files in memory. Those writes travel with its state and do not update the host’s input directory.
- A file over 6 MB cannot be deployed to a Jamixir node. Quake's data is one file of 18.7 MB, so Quake runs only locally.

### 7.8 Start six validators on one machine
- Follow the [setup guide](guide.md#6-a-jam-network-on-your-machine). Put the first three paths in `config.env`
  at the repository root. They point to the tiny Jamixir release directory, Jamboree executable and unpacked
  CoreVM 0.2.0 tools.
```sh
# config.env
JAMIXIR_RELEASE=/path/to/tiny/jamixir
JAMBOREE=/path/to/jamboree
JAM_TOOLS=/path/to/corevm-release

# Terminal
bin/jam-net up
bin/jam-net status
```
- The launcher starts six validators, the builder, monitor and supervisor. Run `status` twice a few slots apart.
  Check that all six validators advance. Watch `bin/jam-net resources` in a second terminal throughout the lab.

### 7.9 Run SQLite locally, then deploy it
```sh
make -C ports/sqlite run JAM_RUN=--packages
make -C ports/sqlite deploy
bin/jam-net stats 1
```
- Both commands use `build/sqlite/sqlite.corevm`, the input directory `ports/sqlite/files` and the arguments
  `sqlite planets.db ".read demo.sql"`. The first runs in the terminal. The second submits to the local chain.
- Replace `1` with the new service ID. Repeat `stats` until the builder reports `Halt`.
  **Ask** how to check the SQL answer now that the program has stopped.

### 7.10 Find your VM in the monitor
- **Show** `docs/img/monitor.png`. Open the [monitor](http://127.0.0.1:4173) with RPC `ws://127.0.0.1:19800`.
- Choose *VMs*, select the service and VM from the deployment and click *Apply*.
  The screenshot shows games. For SQLite, find the `integrity_check` result and check that it says `ok`.

### 7.11 Did the package estimates hold up?
```sh
make -C ports/leveldb run JAM_RUN=--packages
make -C ports/leveldb deploy
```

| Guest | Standalone estimate | Builder events on JAM | Monitor output |
|---|---|---|---|
| SQLite | 1 package | `Halt` | `ok` |
| LevelDB | 2 packages | `OutOfGas` then `Halt` | `PASS` |

- The local LevelDB test used 1,222,600,514 guest gas. Compare the 17 December estimates with
  [the network run on 16 December](node-tests.md). Both counts matched in this example.
- **Say** that `OutOfGas` ends one slice of work. The next package restored LevelDB’s state and finished the test.

### 7.12 Send a signed command to Zork
```sh
make -C ports/zork run

bin/jam-net key HEX
make -C ports/zork deploy
```
- Type `open mailbox` locally, then exit. On the running lab, replace `HEX` with the monitor’s public
  *Input key* before deployment. A new key applies only to future VMs.
- Select the VM, choose *Maximize* and connect *Console* to `http://127.0.0.1:18800`.
  Send `open mailbox`, wait a few slots and send `read leaflet`.
- **Say** that `WaitingForInput` is normal here. The monitor signs a line and the builder carries it into later work.

### 7.13 Choose a Lua script or a live prompt
```text
make -C ports/lua run
make -C ports/lua deploy ARGS=-i

print(6 * 7)
```
- The default `demo.lua` draws a fractal and keeps a diary. To try the prompt locally use `make -C ports/lua run ARGS=-i`.
- Set the monitor key before deploying. Enter the last line in *Console* and expect `42`. The recorded test
  checked the prompt. This calculation is an exercise. Omit `ARGS=-i` to deploy the script instead.
- **Ask** what happens if you edit a supplied file after deployment. A new VM is needed to pick up the edit.

### 7.14 What did the six validators agree on?
| Program | Service | Builder outcome | Later finalized slot |
|---|---:|---|---:|
| SQLite | 1 | `Halt` | 10285860 |
| LevelDB | 2 | `Halt` | 10285875 |
| Zork | 3 | `WaitingForInput` | 10285889 |
| Lua | 4 | `WaitingForInput` | 10285902 |

- The monitor showed `ok`, `PASS` and two prompts. These IDs and later checkpoints describe [one run](node-tests.md).
  They do not identify the precise block that ran each instruction.
- **Say** that this early run compared six finalized block hashes. The current test also checks the service account
  at the common block. See slide 10.6.

### 7.15 From a recording to a live game
```sh
make -C ports/gameboy video SECONDS=60

# Choose one game per fresh JAM session
make -C ports/gameboy deploy
make -C ports/doom deploy
make -C ports/tyrian deploy
```
- Open `build/gameboy/video.mp4` with the player unmuted. The local recording includes stereo sound by default.
  The recipe sets `SECONDS ?= 20`. Choose `SECONDS=60` for a minute or `SECONDS=120` for two minutes.
  This changes the length of the local recording. A new recording replaces the default MP4. Recording requires FFmpeg.
- **For projection**, double the recorded picture from 480 × 432 to 960 × 864. Copy the audio unchanged.
  Scaling after the run leaves the guest’s gas use and package sizes unchanged.
```sh
ffmpeg -n -i build/gameboy/video.mp4 -vf "scale=iw*2:ih*2:flags=neighbor" -c:a copy build/gameboy/video-2x.mp4
```
- For live play, start a fresh lab, set the input key and deploy **one** game. DOOM needs the `doom-data` files
  in the CoreVM release. The other recipes fetch their own game data.
- Maximize the VM and click the picture for sound. In *Console*, send `Up:2 Left_Ctrl Return`.
  This holds the up arrow for two seconds, then presses Ctrl and Enter. Allow a few slots for the response.
- Shut down with `bin/jam-net down` before starting another game.

### 7.16 Why do the video guests keep running?
- **Show** the number of segments exported by the first three packages in each run.

| Program | Package 1 | Package 2 | Package 3 |
|---|---:|---:|---:|
| Game Boy | 374 | 412 | 381 |
| DOOM | 198 | 380 | 380 |
| Tyrian | 114 | 1,049 | 1,486 |

- **Say** that `OutOfGas` ends the current slice. The next package resumes the guest.
  These numbers count output segments. See [the test record](node-tests.md) and check the monitor
  for a visible picture. Reproduce with `tests/network.sh gameboy doom tyrian`.

### 7.17 What fills the disk of a node?
- In a long session with video, six nodes kept 28 GiB: data shards and work bundles in RocksDB. They accounted for 92.0% and 7.3%
  of logical value bytes respectively. Other records made up 0.7%.
- **Say** that compression changes disk usage. Disk files cannot establish which process ran out of RAM.

### 7.18 How much memory did the network use?
- **Show** the memory and disk chart from the first monitored run in [the test record](node-tests.md).
- The peak was 1,988 MiB of summed RSS. Watch `bin/jam-net resources` while a program runs.
- **Say** that shared pages can be counted more than once. Sampling can overshoot the thresholds.
  The default stop thresholds are 4,096 MiB of RSS and 2,048 MiB on disk.

### 7.19 When should you stop the network?
```sh
bin/jam-net resources
bin/jam-net down
cat build/net-runs/current/stopped
```
- Watch the first command during the run. The supervisor stops at 4 GiB combined RSS, 2 GiB on disk or
  15 minutes by default. It also watches for host pressure, swap growth, low free space, lost processes
  and stalled finality. These are [local operating limits](node-tests.md#resource-controls-and-recovery).
- Save the monitor output and IDs before shutdown. A clean stop discards this session’s databases.
  Logs remain. Read `stopped` for the reason and peaks. The next launch changes the `current` link.

### 7.20 Deploy to an existing JAM network
- **Say** that `make deploy` targets the local lab. For an existing compatible network, confirm access,
  service creation, endowment requirements and budgets with its operator. Only submit files intended for that network.
- From the repository root, put the CoreVM 0.2.0 tools on `PATH`. In the shell, set `JAM_TOOLS` to the release
  directory and `RPC` to the operator’s endpoint.
```sh
make -C ports/sqlite
jamt --rpc "$RPC" vm new --corevm "$JAM_TOOLS/corevm.jam" \
  --root ports/sqlite/files build/sqlite/sqlite.corevm \
  sqlite planets.db ".read demo.sql"
```
- Record the returned IDs, confirm builder coverage and point the monitor at the same RPC.
  This is the [procedure for an existing network](guide.md#any-network). The measurements above used the local chain.

### 7.21 What goes with each .corevm file?
| Port | Input directory for --root | Arguments after the .corevm file |
|---|---|---|
| SQLite | `ports/sqlite/files` | `sqlite planets.db ".read demo.sql"` |
| LevelDB | None | `leveldb` |
| Zork | `ports/zork/data` | `zork zork1.z3` |
| Lua | `ports/lua/files` | `lua demo.lua` or `lua -i` |
| Game Boy | `ports/gameboy/data` | `gameboy tobu.gb` |
| DOOM | `ports/doom/data` | `doom -iwad doom1.wad` |
| Tyrian | `ports/tyrian/data` | `tyrian --data=/` |
| Bitcoin | None | `bitcoin` or `bitcoin --console` |
| JavaScript | `ports/javascript/files` | `javascript --std _jam.js demo.js` |
| ripgrep | `ports/ripgrep/files` | `ripgrep --no-config --line-number --heading jam` |

- Build and run the port locally first to prepare its files. Use `build/NAME/NAME.corevm` in place of SQLite
  in slide 7.20. Omit `--root` for a port with no input directory. Pick one argument list for Lua or Bitcoin.
- Inspect `make -n -C ports/NAME deploy` for the recipe. Preserve guest settings such as `--env JAM_AUDIO=12000`.
  For live input, pass `--input-key HEX` before the guest binary. Flags for `jam-run` stay local.
- `bin/jam-js`, `bin/jam-elixir` and `bin/jam-go` build their own `.corevm` in `build/` and deploy it with `--network`.

### 7.22 Who keeps the service running?
```sh
# If you operate the builder for this service
corevm-builder --rpc "$RPC" --services ID

# In another terminal
corevm-monitor
```
- Replace `ID` with the returned service ID. If the operator provides a builder, confirm it covers your service.
  If you provide it, keep it connected while the VM needs new work.
- Point the monitor at the target RPC. Confirm the signed input endpoint and check the service at a finalized
  block on that network. The local checker is tied to six loopback addresses.
- **Ask** who retires the service. Closing the monitor or stopping the local lab cannot stop a remote service.
  Follow the operator’s procedure.

---

## Module 8. Making it cheap enough

### 8.1 The sum for a game
- 30 pictures per second × 6 seconds = 180 pictures per package, to run at real speed
- Game Boy: 12.5 million gas per picture, 1 billion per package
- 1,000 ÷ 12.5 = 80 at most. Memory, output and the fixed part leave 60. That is 33% of real speed
- With 5 billion per package, the prediction is 163%

### 8.2 Level 1: the compiler
- A compiler has hundreds of options. "Unrolling" repeats the body of a loop to jump less
- `make tune` compares twelve settings with the default. Game Boy: 28% → 33%
- Lesson learned: less gas in the program is not always faster on the network, because a larger program also costs

### 8.3 Level 2: ask for less
- Less sound per second, fewer or smaller pictures
- Tyrian, with its patch: 24% → 33%, only from the sound
- DOOM, with its patch: 31% → 46% with 15 pictures a second instead of 30, `VIDEO=@15`. The game itself keeps its 35 steps a second

### 8.4 Level 3: find the expensive function
- `make profile` is the profiler you know
- DOOM drew in 256 colors, converted to millions, and our driver converted **back**
- A short patch hands over the original picture: 9% → 25%
- DOOM also drew pictures that were never sent. Now it waits for the next one that goes out: 25% → 31%
- Lesson: the largest gain came from work that should not exist

### 8.5 The results
- **Show:**

| Game | Speed, 1 billion gas | Speed, 5 billion (predicted) |
|---|---|---|
| Game Boy | 33% | 163% |
| Tyrian, changed | 33% | 99% |
| DOOM, changed | 31% | 80%, and 100% with `CODEC=4`, both seen on the network |
| DOOM, changed, 15 pictures a second | 46% | not known |
| DOOM, original | 9% | 65% |
| Quake, changed | 3% | 21% |

- All these numbers are predictions of `jam-run`. On the network they were within about 5% where we compared

### 8.6 How much gas does your machine have room for?
```sh
bin/jam-net up
make -C ports/gameboy deploy      # anything that runs out of gas in each package
bin/jam-net refines               # after a minute
```
- Each slot brings one package. The builder runs it, then three nodes refine it at once, in the lab all on one machine
- All of it has to fit in 6 seconds: the builder does not start the next package before the guarantee of the last one is in a block
- **Show** the slowest Game Boy package on an Apple M3 Max, with 1 billion gas:
```text
0 s     0.12 s           1.05 s                  2.38 s                     6 s
|-block-|---- builder ----|--- refine, 3 nodes ---| guarantee ready ... next block
```
- `refines` estimates how much gas fits, with 0.5 s to spare: about 2.4 billion, and 1.6 to 2 with DOOM
- Tried with 3 billion: each guarantee of DOOM was 1.4 to 2.6 s late, and DOOM got a package every two slots at best
- The 5-billion column of slide 8.5 needs faster validators. On Linux the PVM of the nodes compiles programs, and each refine takes
  less than 0.3 s
- Without a network, `make run` gives the speed of the PVM in `gas … in … s on this machine`. On this machine:
  0.53 billion gas a second for DOOM, 0.70 for Game Boy
- **Ask** why they differ. Gas estimates the cycles of a model processor that does several instructions at once. The PVM of this
  machine is an interpreter, one instruction at a time, and DOOM needs 30% more instructions of the Mac for each gas
- A refine uses one core. More cores run more packages side by side, not one package faster
- **Ask** what changes on a real network. Each validator has its own machine, and the builder is somebody else's

---

## Module 9. Other languages

### 9.1 Two ways to bring a language
- **Show** the two roads.
```text
Compiled     Rust, Go with TinyGo, C through WebAssembly → RISC-V → PVM                  near the cost of C
Interpreted  JavaScript (QuickJS-ng), Elixir (AtomVM): the interpreter is a C program
             on the PVM, and it reads the script                                         70 to 300 times C
```
- The interpreter is ported once, like any other C program. Then each script runs inside it, inside the PVM
- **Say** that every language goes through the same drivers: files, time and output arrive the same way

### 9.2 Rust: cargo with another target
```sh
cd my-program
/path/to/jam-ports/bin/jam-cargo run --release -- ARGS
/path/to/jam-ports/bin/jam-cargo test --release
```
- The whole standard library: collections, files, threads, channels. The network and other processes give a normal error
- A small program costs less than 1 million gas. ripgrep, unchanged, searches a few files for 15 million
- **Say** that a panic ends the program after its message: there is no `catch_unwind`

### 9.3 WebAssembly: one more step to C
```text
program.wasm → wasm2c → C → jam-cc → PVM
```
- `bin/jam-wasm FILE.wasm` takes any program for wasm32 with WASI. WASI is 46 small functions in `drivers/wasm/wasi.c`
- wasm2c checks the bounds of each memory access. Through WebAssembly, `fib(27)` in C costs 1.01 times as much,
  and sorting 1.6 times, from those checks
- **Ask** why a WebAssembly program cannot open a socket here. WASI asks the drivers, and they have no network

### 9.4 Go: two compilers
```sh
bin/jam-go ports/go/demo.go one two        # with TinyGo
bin/jam-go --gc ports/go/demo.go           # with Go's own compiler
```

| `fib(27)` | Gas | Against C |
|---|---|---|
| C | 28.9 million | 1 |
| Go with TinyGo | 39.7 million | 1.4 |
| Go with Go's compiler | 455 million | 16 |

- Go's compiler keeps its own stack in memory, so that it can stop any goroutine. Its demo is 5.3 MB, TinyGo's 1.0 MB
- With TinyGo, `int` has 32 bits: use `int64` for large numbers
- **Say** that the cost comes from the compiler that made the WebAssembly, not from the road to the PVM

### 9.5 JavaScript: an engine inside the PVM
```sh
bin/jam-js FILE.js ARGS
bin/jam-js --network FILE.js ARGS
```
- QuickJS-ng 0.18.0, unchanged: modern JavaScript, and a small part of Node.js in `_jam.js`:
  `require`, `fs` (only the `Sync` functions), `path`, `process`
- No network, `fetch` or `Buffer`. A script sees only the files that you name. On a network they become public
- A small script takes 70 to 100 million gas, a tenth of a package. `fib(25)`: about 800 million

### 9.6 Elixir: a small BEAM
```sh
bin/jam-elixir FILE.ex ARGS
```
- AtomVM 0.7.0-beta.0 runs the BEAM files that your own Elixir compiles. Processes, `GenServer`, `Task`, ETS, maps and structs work
- Not there: integers of more than 256 bits, `Regex`, `:crypto`, the network, distribution
- `drivers/elixir` adds what AtomVM lacks of OTP: `File`, `gen:start` for `GenServer`, `persistent_term`
- **Say** the lesson of the heap: with AtomVM's default growth a deep recursion took 39 billion gas.
  Growing as on the BEAM, it took 0.4 billion

### 9.7 What a language costs
| | C | Rust | JavaScript | Elixir |
|---|---|---|---|---|
| Hello | 8 thousand | 33 thousand | 74 million | 18 million |
| `fib(25)`, recursive | 11 million | 11 million | 793 million | 1,203 million |
| Squares of 1 to 100,000: map, filter, sum | 9.7 million | 9.5 million | 1,711 million | 2,804 million |

- Compiled languages land near C. An interpreter costs 70 to 300 times as much: it reads each instruction of the script
  and does it with dozens of PVM instructions
- A package has 1 billion gas: a JavaScript or Elixir program does in a whole package what C does in a hundredth of one
- **Ask** when an interpreter is still worth it. When the program is small, or when it waits more than it computes

### 9.8 See what a program prints
```sh
bin/jam-deploy build/lua/lua.corevm --root ports/lua/files -- lua demo.lua
bin/jam-output SERVICE
```
- `jam-output` follows the output in the terminal, from the logs of the nodes, until the program ends or waits for input
- **Say** that the `--network` option of `jam-js`, `jam-elixir` and `jam-go` uses these two

### 9.9 How do we know each language works?
- `tests/rust.sh`, `tests/javascript.sh`, `tests/elixir.sh` and `tests/go.sh` compare the PVM with the same program on the machine
- JavaScript: 91 of 92 test scripts of the engine. Elixir: 68 of 72 checks of its tour. Go: 38 of 38. ripgrep: ten searches, the same results
- **Ask** where the differences are listed. In the [guide](guide.md#10-what-runs-today), with the reason for each

---

## Module 10. How do we know that it works?

### 10.1 Compare native output with the standalone PVM
- `tests/run.sh` compares native and standalone PVM output byte for byte. It also checks guest-specific
  expectations and repeats the core tests with link-time optimization.
- **Ask** whether that tells us a builder can deliver work or validators can finalize the result.

### 10.2 Use somebody else's tests
- LevelDB, a database by Google, has 30 test programs. Without changing them, 27 pass whole
- The other three hit known limits: other processes, spinning threads, waiting for time to pass

### 10.3 From zero
- The installation in an empty directory found a bug that was invisible on the author's machine: C++ only worked because it was already installed

### 10.4 A fresh pair of eyes
- Two reviewers found about 40 problems after all the tests had passed
- Example: SQLite asks "does anybody have this file locked?" and our driver always said yes
- Lesson: tests show what you thought of. Read `docs/known-issues.md`

### 10.5 Run the ports on six validators
```sh
tests/network.sh --watch gameboy
tests/network.sh sqlite leveldb
tests/network.sh zork lua
tests/network.sh gameboy doom tyrian
tests/network.sh bitcoin
```
- Choose one line from the repository root with the lab stopped. Without arguments, `tests/network.sh` runs
  the seven original ports. Request Bitcoin explicitly. Watch `bin/jam-net resources` in another terminal.
- For a demo, use the first command. Select the printed service and VM in the monitor. After verification,
  the game keeps running until **Ctrl+C** or a supervisor limit. The default time limit is 15 minutes from startup.
- The other commands stop automatically after the checks. Each continuous video workload ends its session.
- Look for `Halt` in batch jobs, `WaitingForInput` in consoles and three `OutOfGas` slices with multiple output
  segments in games. The script checks log events and service agreement. Read text and pictures in the monitor.

### 10.6 Did all six nodes finalize the same state?
```sh
# After SQLite halts. Deploy shows the service ID in hexadecimal; finality.py takes it in decimal
run=build/net-runs/current
python3 tests/finality.py "$run" sqlite $((16#1))
tail -1 "$run/consensus.jsonl"
```
- Run this during a manual session, before shutdown. Replace `1` with the service ID that deploy showed. The automated test
  calls it for you.
- **Show** an example with five tips at slot 51 and one at 50. Walk back along parent links to compare the
  same block at 50. In the actual test all six must first advance at least three slots past the highest starting tip.
- The check compares the six header hashes and nonempty `serviceData` bytes at that block.
  `consensus.jsonl` records the tips, common block and SHA-256 digest of the account.
  Check the SQL result separately.

### 10.7 What to check when a VM looks stuck
| What you see | What it can mean | What to check next |
|---|---|---|
| No VM appears | The monitor may be on a different chain. | Match the RPC and both IDs. Check the builder log for work. |
| WaitingForInput | A console is ready for a command. | Use the key set before deployment. Check the Console connection. |
| Repeated OutOfGas | A game can take many packages. | Look for new output segments and a changing picture. |
| Trap or refine failure | A guest fault or a package that exceeds a limit can stop progress. | Read builder.log. Run locally with --profile and inspect page counts. |
| Finality stalls | A validator may be behind or the host may be under pressure. | Check status and resources. If the run stopped, read the stop reason. |

- **Show** `bin/jam-net stats` for the service and `bin/jam-net resources` for the host.
  Look in `build/net-runs/current` for `builder.log`, `samples.csv`, `watch.log` and `stopped`.
- **Say** that a single `OutOfGas` only means a slice ended. Check what happens next before retrying.

---

## Module 11. Practice

### 11.1 Exercise 1. Run Hello, JAM in 15 minutes
```sh
cd jam-ports
export PATH="$PWD/sysroot/bin:$PATH"
cat > /tmp/hello.c <<'EOF'
#include <stdio.h>
int main(void) { puts("Hello, JAM"); return 0; }
EOF
jam-cc -O2 /tmp/hello.c -o /tmp/hello.elf
jam-link /tmp/hello.elf -o /tmp/hello.corevm
jam-run /tmp/hello.corevm hello
```
- Find the gas total. Add a second line of output, rebuild and measure how much the cost changes.

### 11.2 Exercise 2. Compare two Zork prompts
```sh
make -C ports/zork run

bin/jam-net key HEX
make -C ports/zork deploy
```
- Type `open mailbox` and `read leaflet` locally, then repeat in the monitor. Use slides 7.8 and 7.12 to
  start the lab and register the public input key. Which driver takes the input? Where do you see the delay?
- **Say** that the guest waits for signed input to arrive in another work package. Stop the lab afterwards.

### 11.3 Exercise 3. Change a Lua script
```sh
make -C ports/lua run
make -C ports/lua deploy
```
- Add `print(42)` and `os.exit(0)` at the top of `ports/lua/files/demo.lua`. Find the value in the terminal.
  Then deploy to the running lab and check the monitor. Change the file again. When will the VM see that edit?
- **Say** that the initial files arrive at deployment. Restore the script and shut down the lab when done.

### 11.4 Exercise 4: crash on purpose (20 minutes)
- Write to the address `NULL` and run it. Then build with `jam-cc -g` and `jam-link -g`, and run with `--profile`
- Compare the reported source line with the failing instruction. For an inlined example, see `tests/known-issues/inl.c`

### 11.5 Exercise 5. Take your port to JAM
```sh
make -C ports/NAME run JAM_RUN=--packages
make -C ports/NAME deploy
```
- Choose a small terminal program in C. Adapt the Lua Makefile and replace `NAME` with your port.
  Compare native and standalone output. Which files and arguments must travel with the program?
- Deploy it to the running lab. For an interactive guest, register the input key first.
  Compare the output and package count with your prediction. Stop the lab afterwards.

### 11.6 Exercise 6: fix a bug (1 hour)
- Revisit issue 2 in `docs/known-issues.md`. Run `tests/known-issues/pwrite_negative.c`, explain why the offset check must precede pointer arithmetic, add another boundary case and run `tests/run.sh`

### 11.7 Run an offline Bitcoin node inside JAM
```sh
tests/bitcoin.sh
tests/network.sh bitcoin
```
- Start with a stopped lab. Both runs use Mako and historical Bitcoin mainnet blocks. A modified nonce must fail.
  The standalone test also submits block 11 through the console. The live JAM batch checks blocks 1–10.
- **Say** that the JAM validators exchange messages while the guest remains offline to Bitcoin.
  It has no peers or wallet. See the [port notes](../ports/bitcoin/README.md).
- To watch the batch, start the lab manually, run `make -C ports/bitcoin deploy` and select the VM in the monitor.
  For live console commands, set the input key first and deploy with `ARGS=--console`. Stop the lab after the demo.

### 11.8 How do we know the Bitcoin node worked?
- Check the height and block hash, reopen the chain database and read the unspent coinbase output.
- **Show** `make -C ports/bitcoin run ARGS=--console`. Enter `getblockcount` and `getbestblockhash`.
- **Say** that the local test submits block 11 through the console. The six-validator batch uses blocks 1 to 10.
  The guest halted in one package. All six validators agreed on the account at JAM slot 10286068.
  Compare the Bitcoin block hash with the separate JAM block hash in the [finality record](node-tests.md#bitcoin-evidence).

### 11.9 Exercise 8. Verify one deployment
```text
Standalone    input, expected output, gas, package estimate
JAM service   service ID, VM ID, package count, result
Finality      common slot, block hash, account digest
Shutdown      peak RAM, disk use, stop reason
```
- Choose SQLite or LevelDB. Use the same input on both paths. Record your prediction before deployment.
  Use slides 7.8–7.11 and 10.6 to collect the evidence. Supply your port name and service ID to the finality check.
- **Ask** students to explain any difference in package counts. Look for an independent check of guest output
  alongside the finalized block and account digest. Read `stopped` after `bin/jam-net down`.

### 11.10 Exercise 9. One function, four languages
```sh
bin/jam-js fib.js
bin/jam-elixir fib.ex
bin/jam-go fib.go
```
- Write a recursive `fib(25)` in C, JavaScript, Elixir and Go, and print the result. Build the C one as in exercise 1
- Put the gas of each in a table. Which ones are within twice the cost of C, and why? Compare with slide 9.7

---

## Module 12. Review

### 12.1 Questions
1. Why does DOOM not notice that it is on JAM?
2. Why is there no real clock on JAM?
3. What happens when the gas of a package is over?
4. Why can a program use only 11.8 MB?
5. What is the difference between `jam-cc` and `jam-link`?
6. Why did DOOM become almost three times faster with a short patch?
7. A program with `while (!done) {}` in a thread hangs. Why?
8. Why does adding two `double`s cost more than adding two `int`s?
9. Why does `fib(25)` cost a hundred times more in Elixir than in C?
10. Why can a laptop not run DOOM on the lab with 5 billion gas in each package?
11. Why does a picture of Quake cost so much more than a picture of DOOM?

### 12.2 Answers
1. It only talks to libc, and our drivers answer the system calls
2. Validators that repeat the run would see different times and disagree
3. Memory and registers are saved, and the next package goes on from there
4. All the memory in use travels with each package
5. `jam-cc` turns C into RISC-V; `jam-link` turns RISC-V into PVM
6. It no longer converts each picture twice
7. Threads take turns, and this one never gives its turn
8. The PVM has no floating point: it is done with many integer instructions
9. AtomVM is an interpreter: it decodes each BEAM instruction every time, and does it with many PVM instructions
10. The builder and three nodes must finish each package within its 6-second slot on that one machine. `bin/jam-net refines` says how much fits
11. Quake draws in 3D with floating point, and the PVM does floating point with integer instructions: about 40% of its gas

### 12.3 Which result proves what?
- **Ask** whether `network  2 package(s)`, `Halt` or six matching block hashes prove that LevelDB printed `PASS`.
- **Answer** that the first can be a prediction, the second is a normal stop and the third is agreement on a
  checkpoint. Find `PASS` in the correct VM and check the service account at the common finalized block.
- **Ask** how a Bitcoin node on a live JAM network can be offline to Bitcoin. The JAM nodes communicate.
  The guest reads historical blocks from a fixed input corpus.

---

## Module 13. To keep

### 13.1 Glossary
- **Address**: the number of a byte in memory
- **Assembly**: machine instructions in readable form
- **BEAM**: the virtual machine of Erlang and Elixir. AtomVM is a small one
- **Builder**: the program that runs a guest first and packs its work packages
- **Cross-compile**: build for another kind of machine
- **Data availability**: the network guarantees that the output can be read
- **Driver**: code that answers for a device or a service
- **ELF**: the file format of a compiled program
- **Gas**: the price of running instructions
- **Guarantor**: one of the validators that refine the packages of a core. Three per core in the lab
- **Interpreter**: a program that reads another program and does what it says, instruction by instruction
- **ISA**: the instructions that a processor understands
- **libc, musl**: the standard library of C, and the one we use
- **Linker**: joins the compiled pieces into a program
- **Page**: 4 KB of memory
- **Pointer**: a variable that holds an address
- **PVM**: the virtual processor of JAM
- **Refine**: the heavy part of the work, on one core
- **Register**: a box inside the processor
- **Segment**: 4,104 bytes of output
- **Slot**: 6 seconds
- **System call**: a request to the operating system
- **WASI**: the system calls of WebAssembly
- **WebAssembly**: a portable instruction set that many languages compile to
- **Work package**: a bag of work with a fixed amount of gas

### 13.2 Where to read the code, in this order
1. `ports/lua/Makefile`: a whole port
2. `drivers/jam/clock.c` for a short example of a driver
3. `drivers/jam/syscall.c`: the door
4. `drivers/jam/console.c`, then `files.c`
5. `drivers/jam/threads.c`: the hardest one. Start with `give_way`
6. `tools/jam-run/src/network.rs`: the bill of a package
7. `drivers/wasm/wasi.c`: a whole system interface in 46 functions
8. `bin/jam-elixir` and `drivers/elixir`: how a virtual machine finds its library

### 13.3 To go further
- `docs/guide.md`, the guide of this project
- The Gray Paper, the specification of JAM: start with the introduction, leave the formulas for later
- *The C Programming Language*, Kernighan and Ritchie, chapters 1 and 5
- *Crafting Interpreters*, Robert Nystrom, free online: it builds a virtual machine, first in Java and then in C
