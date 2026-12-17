// A thread with a stack of its own that the program gives it: who writes below it?
#include <dirent.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
static unsigned char memory[256 * 1024] __attribute__((aligned(4096)));
static void *nothing(void *x) { return NULL; }
static void *open_one(void *x) { close(open("a.txt", O_RDONLY)); return NULL; }
static void *stat_one(void *x) { struct stat st; stat("a.txt", &st); return NULL; }
static void *remove_dir(void *x) { mkdir("z", 0755); rmdir("z"); return NULL; }
static void run(const char *name, void *(*f)(void *), size_t size) {
	pthread_attr_t a;
	pthread_t t;
	memset(memory, 0x5a, sizeof memory);
	unsigned char *stack = memory + 128 * 1024;
	pthread_attr_init(&a);
	int error = pthread_attr_setstack(&a, stack, size);
	if (!error) error = pthread_create(&t, &a, f, NULL);
	if (error) { printf("%s: error %d\n", name, error); return; }
	pthread_join(t, NULL);
	long below = 0;
	for (unsigned char *p = memory; p < stack; p++) if (*p != 0x5a) { below = stack - p; break; }
	printf("%s with a stack of %zu bytes: %ld bytes below it were written\n", name, size, below);
}
int main(void) {
	run("nothing", nothing, 16384), run("stat", stat_one, 16384), run("open", open_one, 16384), run("rmdir", remove_dir, 16384);
#ifndef __APPLE__
	run("nothing", nothing, 8192), run("stat", stat_one, 8192), run("open", open_one, 8192), run("rmdir", remove_dir, 8192);
	run("nothing", nothing, 2048), run("stat", stat_one, 2048), run("open", open_one, 2048), run("rmdir", remove_dir, 2048);
#endif
	printf("PTHREAD_STACK_MIN %d\n", (int)PTHREAD_STACK_MIN);
	return 0;
}
