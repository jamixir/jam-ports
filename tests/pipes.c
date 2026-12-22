// pipe and socketpair between threads and in loops of events
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

static char big[300000], got[300000];

static void *write_big(void *fd) {
	printf("wrote %zd\n", write(*(int *)fd, big, sizeof big));
	close(*(int *)fd);
	return NULL;
}

static void *late(void *fd) {
	usleep(30000);
	write(*(int *)fd, "!", 1);
	return NULL;
}

static void *echo(void *fd) {
	char text[100];
	for (ssize_t n; (n = recv(*(int *)fd, text, sizeof text, 0)) > 0;) send(*(int *)fd, text, n, 0);
	close(*(int *)fd);
	return NULL;
}

int main(void) {
	int p[2], s[2], n;
	char text[100] = "";
	pthread_t thread;
	struct stat st;
	signal(SIGPIPE, SIG_IGN);

	printf("pipe %d\n", pipe(p));
	printf("write %zd\n", write(p[1], "hello ", 6));
	struct iovec parts[] = {{"pipe", 4}, {" world", 6}}, rooms[] = {{text, 3}, {text + 3, 50}};
	printf("writev %zd\n", writev(p[1], parts, 2));
	ioctl(p[0], FIONREAD, &n);
	printf("%d bytes wait\n", n);
	printf("readv %zd", readv(p[0], rooms, 2));
	printf(" %s\n", text);
	fstat(p[0], &st);
	printf("fifo %d, seek %d", S_ISFIFO(st.st_mode), (int)lseek(p[0], 0, SEEK_CUR));
	printf(" %d\n", errno == ESPIPE);
	printf("the wrong end: %zd", read(p[1], text, 1));
	printf(" %s\n", strerror(errno));

	fcntl(p[0], F_SETFL, O_NONBLOCK);
	printf("empty: %zd", read(p[0], text, 1));
	printf(" %d\n", errno == EAGAIN);
	fcntl(p[1], F_SETFL, O_NONBLOCK);
	long total = 0;
	for (ssize_t k; (k = write(p[1], big, 1000)) > 0;) total += k;
	printf("full: %d, after more than a page %d\n", errno == EAGAIN, total > 4096);
	struct pollfd ends[] = {{p[0], POLLIN}, {p[1], POLLOUT}};
	n = poll(ends, 2, 0);  // apart: compilers evaluate the arguments of a call in different orders
	printf("poll %d: %d %d\n", n, ends[0].revents & POLLIN, ends[1].revents & POLLOUT);
	while (read(p[0], got, sizeof got) > 0) {}
	printf("poll %d:", poll(ends, 2, 0));
	printf(" %d %d\n", ends[0].revents & POLLIN, ends[1].revents & POLLOUT);

	// It waits for another thread, with a limit and without it
	printf("in time %d\n", poll(ends, 1, 5));
	pthread_create(&thread, NULL, late, &p[1]);
	printf("poll waits %d\n", poll(ends, 1, -1));
	pthread_join(thread, NULL);
	read(p[0], text, 1);
	pthread_create(&thread, NULL, late, &p[1]);
	fd_set set;
	FD_ZERO(&set);
	FD_SET(p[0], &set);
	struct timeval second = {1, 0};
	printf("select waits %d", select(p[0] + 1, &set, NULL, NULL, &second));
	printf(" %d\n", FD_ISSET(p[0], &set) != 0);
	pthread_join(thread, NULL);
	read(p[0], text, 1);

	close(p[1]);
	printf("no writer: %zd\n", read(p[0], text, 1));
	close(p[0]);
	pipe(p), close(p[0]);
	printf("no reader: %zd", write(p[1], "x", 1));
	printf(" %s\n", strerror(errno));
	close(p[1]);

	for (size_t i = 0; i < sizeof big; i++) big[i] = i * 7 + i / 251;
	pipe(p);
	pthread_create(&thread, NULL, write_big, &p[1]);
	for (total = 0; (n = read(p[0], got + total, sizeof got - total < 7777 ? sizeof got - total : 7777)) > 0;) total += n;
	pthread_join(thread, NULL);
	printf("read %ld, the same %d\n", total, !memcmp(big, got, sizeof big));
	close(p[0]);

	printf("socketpair %d\n", socketpair(AF_UNIX, SOCK_STREAM, 0, s));
	pthread_create(&thread, NULL, echo, &s[1]);
	for (int i = 0; i < 3; i++) {
		snprintf(text, sizeof text, "message %d", i);
		send(s[0], text, strlen(text) + 1, 0);
		memset(text, 0, sizeof text);
		recv(s[0], text, sizeof text, 0);
		puts(text);
	}
	struct sockaddr_storage name;
	socklen_t size = sizeof name;
	n = getsockname(s[0], (struct sockaddr *)&name, &size);
	printf("getsockname %d, unix %d\n", n, name.ss_family == AF_UNIX);
	int type, error = 1;
	size = sizeof type, getsockopt(s[0], SOL_SOCKET, SO_TYPE, &type, &size);
	size = sizeof error, getsockopt(s[0], SOL_SOCKET, SO_ERROR, &error, &size);
	printf("stream %d, error %d\n", type == SOCK_STREAM, error);
	int file = open("a.txt", O_RDONLY);
	printf("a file is not a socket: %zd", send(file, "x", 1, 0));
	printf(" %d\n", errno == ENOTSOCK);
	for (n = 0; n < 1000 && !pipe(p); n++) close(p[0]), close(p[1]);
	printf("opened and closed %d times\n", n);
}
