#include <stdio.h>
// A trap of 4 bytes, which is what "unimp" is when compressed instructions are off
int main(int argc, char **argv) {
	printf("before\n"); fflush(stdout);
	if (argc == 1) __asm__ volatile(".option push\n.option norvc\nunimp\n.option pop");
	else __asm__ volatile("unimp");
	printf("after a trap: this must not be printed\n");
	return 0;
}
