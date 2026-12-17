// A program that only mentions pthread_cancel: is open/read/write/usleep still right?
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
	if (argc > 5) pthread_cancel(pthread_self());
	char b[10] = "";
	int fd = open("a.txt", O_RDONLY);
	printf("open %d %s\n", fd >= 3, fd < 0 ? strerror(errno) : "");
	fflush(stdout);
	long got = read(fd, b, 6);
	printf("read %ld %s\n", got, b);
	fflush(stdout);
	printf("usleep %d\n", usleep(1000));
	return 0;
}
