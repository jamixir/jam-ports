#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#define PAGE 16384          // a whole number of pages here and on a Mac
static char *map(size_t pages) { return mmap(NULL, pages * PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); }
int main(void) {
	char *p = map(2);
	printf("munmap twice: %d %d\n", munmap(p, 2 * PAGE), munmap(p, 2 * PAGE));   // POSIX: the second one does nothing
	char *a = map(2), *b = map(2);
	strcpy(a, "data of a"), strcpy(b, "data of b");
	printf("a == b: %d, a holds \"%s\"\n", a == b, a);
	char *q = map(3);
	printf("the middle, then all: %d %d\n", munmap(q + PAGE, PAGE), munmap(q, 3 * PAGE));
	char *c = map(1), *d = map(3);
	strcpy(c, "data of c"), memset(d, 'd', 3 * PAGE);
	printf("c holds \"%.9s\"\n", c);
	return 0;
}
