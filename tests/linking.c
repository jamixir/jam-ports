// What jam-link does for the linker of the PVM: functions to call before and after main, and weak symbols
// that nobody defines.
#include <stdio.h>

__attribute__((weak)) void nobody(void);
__attribute__((weak)) extern int nothing;
typedef void (*function)(void);
static const function table[] = {nobody, (function)puts};

__attribute__((constructor)) static void second(void) { puts("second constructor"); }
__attribute__((constructor(101))) static void first(void) { puts("first constructor"); }
__attribute__((destructor)) static void last(void) { puts("destructor"); }

int main(int argc, char **argv) {
	if (nobody) nobody();
	if (&nothing) nothing = 3;
	printf("null: %d %d %d, not null: %d\n", !nobody, !&nothing, !table[argc - 1], !table[argc]);
	printf("%d %.3Lf %s\n", argc, 2.5L, "after a long double");  // wherever the stack starts
	return 0;
}
