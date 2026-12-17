#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#define PAGE 4096
static volatile unsigned work;
int main(void) {
	char *p = mmap(NULL, 3 * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	memset(p, 7, 3 * PAGE);
	munmap(p, PAGE);                                   // gives back the first page only
	for (long i = 0; i < 3000000; i++) work += i;    // goes on in other work packages
	printf("second page: %d\n", p[PAGE]);
	return 0;
}
