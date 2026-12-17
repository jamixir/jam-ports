// A path that is NULL, as getenv gives it when there is no variable
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void) {
	struct stat st;
	const char *volatile name = getenv("NO_SUCH_VARIABLE");
	errno = 0; printf("access %d %s\n", access(name, F_OK), strerror(errno));
	errno = 0; printf("stat %d %s\n", stat(name, &st), strerror(errno));
	errno = 0; printf("open %d %s\n", open(name, O_RDONLY), strerror(errno));
	errno = 0; FILE *f = fopen(name, "r"); printf("fopen %s, fd %d %s\n", f ? "a file" : "NULL", f ? fileno(f) : -1, strerror(errno));
	return 0;
}
