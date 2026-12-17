// Nobody can walk the stack of a PVM program, so no exception can be caught: it ends the program, after
// saying which one it was. A program that never throws does not notice.
#include "private_typeinfo.h"
#include <cstdio>
#include <cstdlib>
#include <cxxabi.h>
#include <exception>

using __cxxabiv1::__shim_type_info;

extern "C" {

void *__cxa_allocate_exception(size_t size) noexcept {
	return malloc(size);
}

void __cxa_free_exception(void *exception) noexcept {
	free(exception);
}

void __cxa_throw(void *exception, std::type_info *type, void (*)(void *)) {
	char *name = abi::__cxa_demangle(type->name(), nullptr, nullptr, nullptr);
	fprintf(stderr, "exception: %s", name ? name : type->name());
	auto wanted = static_cast<const __shim_type_info *>(&typeid(std::exception));
	if (wanted->can_catch(static_cast<const __shim_type_info *>(type), exception))
		fprintf(stderr, ", %s", static_cast<std::exception *>(exception)->what());
	fputs(". On JAM they cannot be caught\n", stderr);
	abort();
}

// libc++ references this even on the success path of std::promise. Creating an
// exception_ptr requires the same unavailable exception runtime as a throw.
abi::__cxa_exception *__cxa_init_primary_exception(void *, std::type_info *, void (*)(void *)) noexcept {
	fputs("exception_ptr is unavailable on JAM\n", stderr);
	abort();
}

void __cxa_rethrow() {
	fputs("exception: thrown again. On JAM they cannot be caught\n", stderr);
	abort();
}

}
