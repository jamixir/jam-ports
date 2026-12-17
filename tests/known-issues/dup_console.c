// A copy of the console's number, and poll and select of numbers that are not open
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void) {
	errno = 0;
	int copy = fcntl(1, F_DUPFD, 10);
	printf("F_DUPFD of the console: %s%s\n", copy >= 10 ? "a number from 10" : copy < 0 ? strerror(errno) : "wrong: a number that is taken, ", copy >= 0 && copy < 10 ? (char[]){'0' + copy, 0} : "");
	copy = fcntl(1, F_DUPFD_CLOEXEC, 10);
	printf("F_DUPFD_CLOEXEC of the console: %s\n", copy >= 10 ? "a number from 10" : copy < 0 ? strerror(errno) : "wrong: a number that is taken");
	struct pollfd p = {77, POLLIN | POLLOUT, 0};
	int r = poll(&p, 1, 0);
	printf("poll of a number that is not open: %d%s%s\n", r, p.revents & POLLNVAL ? " POLLNVAL" : "", p.revents & POLLIN ? " POLLIN" : "");
	fd_set in;
	FD_ZERO(&in);
	FD_SET(77, &in);
	struct timeval now = {0};
	errno = 0;
	printf("select of it: %d", select(78, &in, NULL, NULL, &now)); printf(" %s\n", strerror(errno));
	struct stat st;
	fstat(1, &st);
	printf("the console's st_blksize is %s\n", st.st_blksize ? "not 0" : "0");
	printf("write of nothing: %ld\n", (long)write(1, "", 0)); fflush(stdout);
	printf("write of nothing from NULL: %ld\n", (long)write(1, NULL, 0)); fflush(stdout);
	close(0);
	printf("after close(0) the first free number is %d\n", open("a.txt", O_RDONLY));
	return 0;
}
