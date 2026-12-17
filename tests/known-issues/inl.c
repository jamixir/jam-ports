#include <stdio.h>
static volatile unsigned sink;
static inline __attribute__((always_inline)) void check(int ok) {
	sink++;
	if (!ok) __builtin_trap();       // line 5
}
static inline __attribute__((always_inline)) void work(int n) {
	for (int i = 0; i < n; i++) sink += i;      // line 8
}
__attribute__((noinline)) static void outer(int argc) {
	work(100000);                    // line 11
	check(argc > 1);                 // line 12
}
int main(int argc, char **argv) {
	outer(argc);                     // line 15
	puts("end");
	return 0;
}
