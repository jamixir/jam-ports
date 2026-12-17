// For tests/pvm.sh: the functions of JIP-9, passed on to a real PVM except for one mistake.
#include <dlfcn.h>
#include <stdint.h>
#include <stdlib.h>

typedef uint64_t u64;

static void *real(const char *name) {
	static void *library;
	if (!library) library = dlopen(REAL, RTLD_NOW | RTLD_LOCAL);
	void *function = library ? dlsym(library, name) : 0;
	if (!function) abort();
	return function;
}

#ifdef NOTHING
#define PASS(type, name, types, args) type name types { return (type)7; }
#else
#define PASS(type, name, types, args) type name types { return ((type(*) types)real(#name)) args; }
#endif

PASS(int, pvm_program_new_standard, (void *b, u64 n, void **p), (b, n, p))
PASS(int, pvm_new_standard, (void *p, void *a, u64 n, u64 pc, u64 gas, void **vm), (p, a, n, pc, gas, vm))
PASS(void, pvm_program_free, (void *p), (p))
PASS(void, pvm_free, (void *vm), (vm))
PASS(u64, pvm_pc_get, (void *vm), (vm))
PASS(void, pvm_registers_get, (void *vm, u64 *r), (vm, r))
PASS(int, pvm_registers_set, (void *vm, u64 *r), (vm, r))
PASS(int, pvm_read, (void *vm, u64 a, void *b, u64 n), (vm, a, b, n))
PASS(int, pvm_write, (void *vm, u64 a, void *b, u64 n), (vm, a, b, n))
PASS(int, pvm_check_access, (void *vm, u64 a, u64 n, uint32_t m), (vm, a, n, m))
PASS(int, pvm_set_access, (void *vm, u64 p, u64 n, uint32_t m), (vm, p, n, m))
PASS(int, pvm_gas_set, (void *vm, u64 gas), (vm, gas))

#ifndef MISSING
PASS(int, pvm_host_return, (void *vm, u64 gas, u64 *r), (vm, gas, r))
PASS(int, pvm_zero, (void *vm, u64 p, u64 n), (vm, p, n))
#endif

static int charged;

#ifdef NOTHING
// Says that all went well, and does nothing
int pvm_program_new(void *b, u64 n, void **p) { *p = &charged; return n < 12 ? 2 : 0; }
int pvm_new(void *p, u64 pc, void **vm) { *vm = &charged; return pc == 1 ? 2 : 0; }
#else
PASS(int, pvm_program_new, (void *b, u64 n, void **p), (b, n, p))
PASS(int, pvm_new, (void *p, u64 pc, void **vm), (p, pc, vm))
#endif

u64 pvm_gas_get(void *vm) {
#ifdef NOTHING
	return 7;
#else
	return ((u64(*)(void *))real("pvm_gas_get"))(vm) - charged;
#endif
}

int pvm_run(void *vm, uint32_t *reason, u64 *arg) {
#if defined CRASHES
	*(volatile int *)16 = 1;
#elif defined HANGS
	for (volatile int i = 0;; i++) {}
#elif defined NO_GAS
	if (!pvm_gas_get(vm)) pvm_gas_set(vm, 1000);
#endif
	int status = ((int (*)(void *, uint32_t *, u64 *))real("pvm_run"))(vm, reason, arg);
#ifdef FAULT_IS_PAGE
	if (*reason == 3) *arg /= 4096;
#endif
#ifdef DEAR
	if (*reason == 4) charged = 1;
#endif
	return status;
}
