// Starts a WebAssembly program that wasm2c translated with --module-name program, with its arguments.
#include <stdio.h>

#include "program.h"
#include "wasm-rt-impl.h"
#include "wasi.h"

int main(int argc, char **argv) {
	static w2c_program program;
	struct w2c_wasi__snapshot__preview1 wasi = {NULL, argc, argv, wasi_open_root()};
	wasm_rt_init();
	wasm2c_program_instantiate(&program, &wasi);
	wasi.memory = w2c_program_memory(&program);
	// A trap of the program comes back here
	wasm_rt_trap_t trap = WASM_RT_SETJMP(g_wasm_rt_jmp_buf);
	if (trap != WASM_RT_TRAP_NONE) {
		fflush(stdout);
		fprintf(stderr, "the WebAssembly program stopped: %s\n", wasm_rt_strerror(trap));
		return 134;
	}
	w2c_program_0x5Fstart(&program);
	wasm2c_program_free(&program);
	wasm_rt_free();
}
