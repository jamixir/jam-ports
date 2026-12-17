// A release starting in the heap cannot give away the stack above it.
#include <stdint.h>
#include <sys/mman.h>
int main(void) {
	volatile int stack_value = 27;
	void *p = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (p == MAP_FAILED) return 1;
	if (munmap(p, (1ull << 32) - (uintptr_t)p)) return 2;
	return stack_value == 27 ? 0 : 3;
}
