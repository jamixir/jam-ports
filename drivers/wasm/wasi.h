// The WASI (preview 1) of a WebAssembly program: what wasm2c passes to each of its imports
#ifndef JAM_WASI_H
#define JAM_WASI_H

#include "wasm-rt.h"

struct w2c_wasi__snapshot__preview1 {
	wasm_rt_memory_t *memory;
	int argc;
	char **argv;
	int root;  // the directory "/" of the program, open, as WASI_ROOT
};

// The number of the one directory that a program starts with. Programs look for it from 3 on.
#define WASI_ROOT 3

// Opens the program's directory "/" as WASI_ROOT. Without it, the program has no files.
int wasi_open_root(void);

#endif
