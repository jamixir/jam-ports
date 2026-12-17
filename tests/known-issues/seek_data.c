// How cp and tar look for holes: where is the first data?
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef __APPLE__
#undef SEEK_DATA
#undef SEEK_HOLE
#define SEEK_DATA 4
#define SEEK_HOLE 3
#else
#define SEEK_DATA 3
#define SEEK_HOLE 4
#endif
int main(void) {
	int fd = open("new", O_CREAT | O_RDWR, 0644);
	write(fd, "0123456789", 10);
	printf("SEEK_DATA %ld, SEEK_HOLE %ld\n", (long)lseek(fd, 0, SEEK_DATA), (long)lseek(fd, 0, SEEK_HOLE));
	errno = 0;
	printf("whence 99: %ld\n", (long)lseek(fd, 0, 99));
	// Writing nothing past the end changes nothing
	lseek(fd, 100, SEEK_SET);
	write(fd, "", 0);
	printf("size %ld\n", (long)lseek(fd, 0, SEEK_END));
	return 0;
}
