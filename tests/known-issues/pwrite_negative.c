// Reject a negative offset before it can address memory preceding the file.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
	char data[65536];
	memset(data, 'X', sizeof data);
	int fd = open("new", O_RDWR | O_CREAT, 0644);
	write(fd, "hello", 5);
	for (int i = 1; i <= 4; i++) {
		char name[10] = {'n', '0' + i, 0};
		int other = open(name, O_RDWR | O_CREAT, 0644);
		write(other, "hello", 5);
	}
	long sizes[] = {16, 4096, 8192, 65536};
	for (int i = 0; i < 4; i++) {
		errno = 0;
		long got = pwrite(fd, data, sizes[i], -sizes[i]);
		printf("pwrite of %ld at -%ld: %ld %s\n", sizes[i], sizes[i], got, strerror(errno));
		fflush(stdout);
	}
	errno = 0;
	printf("pread at -5: %ld", (long)pread(fd, data, 5, -5)); printf(" %s\n", strerror(errno));
	void *p[50];
	for (int i = 0; i < 50; i++) p[i] = malloc(100 * i + 1), memset(p[i], 1, 100 * i + 1);
	for (int i = 0; i < 50; i++) free(p[i]);
	printf("the heap is still right\n");
	return 0;
}
