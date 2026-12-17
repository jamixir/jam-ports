// Interpreters ask how large the stack is, to stop a recursion before its end. argv[1] is the right size.
#define _GNU_SOURCE
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

static char *bottom;

__attribute__((noinline)) static int down(int n) {
	volatile char room[4096];
	room[0] = n;
	if ((char *)room < bottom + 16384) return 1;
	return down(n + 1) + room[0] * 0;
}

int main(int argc, char **argv) {
	size_t right = argc > 1 ? strtoul(argv[1], NULL, 0) : 1 << 20, size;
	struct rlimit limit;
	pthread_attr_t attr;
	void *address;
	getrlimit(RLIMIT_STACK, &limit);
	pthread_getattr_np(pthread_self(), &attr);
	pthread_attr_getstack(&attr, &address, &size);
	bottom = address;
	printf("limit %d, size %d, contains this %d\n", limit.rlim_cur == right, size == right,
		(char *)&size > bottom && (char *)&size < bottom + size);
	printf("all of it can be used %d\n", down(0));
	printf("the first thread has the number of the process %d\n", syscall(SYS_gettid) == getpid());
}
