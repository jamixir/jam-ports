// How the C of wasm2c and its runtime are built for the PVM. Every file of a WebAssembly program includes it first.
#ifndef JAM_WASM_H
#define JAM_WASM_H

// There are not 4 GiB of address space to reserve: memory comes from malloc and each access checks its bounds
#define WASM_RT_USE_MMAP 0
#define WASM_RT_MEMCHECK_BOUNDS_CHECK 1
#define WASM_RT_MEMCHECK_GUARD_PAGES 0

// A stack overflow ends the program as any other on the PVM. Counting the depth of each call cost 4 times the gas
#define WASM_RT_NONCONFORMING_UNCHECKED_STACK_EXHAUSTION 1

#endif
