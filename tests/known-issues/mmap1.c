#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>
#ifndef MAP_ANONYMOUS
#define MAP_ANONYMOUS MAP_ANON
#endif
static const char *why(void *p) { return p == MAP_FAILED ? strerror(errno) : "ok"; }
int main(void) {
	size_t P = sysconf(_SC_PAGESIZE);
	int fd = open("a.txt", O_RDONLY), empty = open("empty", O_CREAT | O_RDWR, 0644), dir = open("d", O_RDONLY), wo = open("wo", O_CREAT | O_WRONLY, 0644);
	write(wo, "x", 1);
	printf("zero length: %s\n", why(mmap(NULL, 0, PROT_READ, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0)));
	printf("empty file: %s\n", why(mmap(NULL, 0, PROT_READ, MAP_PRIVATE, empty, 0)));
	printf("bad fd: %s\n", why(mmap(NULL, 10, PROT_READ, MAP_PRIVATE, 99, 0)));
	printf("directory: %s\n", why(mmap(NULL, 10, PROT_READ, MAP_PRIVATE, dir, 0)));
	printf("write only file: %s\n", why(mmap(NULL, 10, PROT_READ, MAP_PRIVATE, wo, 0)));
	fflush(stdout);
	// A map is zeros, also when its memory was used before
	for (int i = 0; i < 20; i++) {
		unsigned char *p = mmap(NULL, 3 * P, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
		size_t dirty = 0;
		for (size_t j = 0; j < 3 * P; j++) dirty += p[j] != 0;
		if (dirty) { printf("map %d has %zu bytes that are not 0\n", i, dirty); break; }
		memset(p, 0xee, 3 * P);
		munmap(p, 3 * P);
	}
	// Part of a map can go away, and the rest stays
	char *p = mmap(NULL, 8 * P, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	memset(p, 1, 8 * P);
	printf("munmap of the middle: %d\n", munmap(p + 2 * P, 2 * P));
	printf("the rest: %d %d\n", p[0] + p[2 * P - 1], p[4 * P] + p[8 * P - 1]);
	fflush(stdout);
	printf("munmap where there is nothing: %d\n", munmap(p + 2 * P, 2 * P));
	printf("munmap of an address in a page: %d\n", munmap(p + 1, P));
	fflush(stdout);
	// Reserve, then use: MAP_FIXED
	char *r = mmap(NULL, 4 * P, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	char *q = mmap(r + P, P, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);
	printf("MAP_FIXED gives %s\n", q == r + P ? "the address asked for" : q == MAP_FAILED ? strerror(errno) : "another address");
	q = mmap(r, P, PROT_READ, MAP_PRIVATE | MAP_FIXED, fd, 0);
	printf("a file at a fixed address: %.6s\n", r);
	printf("msync %d, madvise %d, mprotect %d\n", msync(r, P, MS_SYNC), madvise(r, P, MADV_NORMAL), mprotect(r, P, PROT_READ));
	return 0;
}
