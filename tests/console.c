// Standard input, as a terminal gives it.
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

int main(void) {
	char line[100];
	struct stat st;
	struct winsize size;
	struct termios settings;
	struct timeval second = {1, 0};
	struct pollfd console = {0, POLLIN, 0};
	fd_set in;
	printf("terminal %d, character device %d\n", isatty(0), fstat(0, &st) == 0 && S_ISCHR(st.st_mode));
	printf("size %d, %dx%d\n", ioctl(0, TIOCGWINSZ, &size), size.ws_col, size.ws_row);
	printf("settings %d, by lines %d\n", tcgetattr(0, &settings), (settings.c_lflag & ICANON) != 0);
	printf("name? "), fflush(stdout);
	printf("hello %s", fgets(line, sizeof line, stdin) ? line : "nobody\n");
	int a, b;
	printf("two numbers? "), fflush(stdout);
	if (scanf("%d %d", &a, &b) == 2) printf("%d + %d = %d\n", a, b, a + b);
	getchar();
	FD_ZERO(&in);
	FD_SET(0, &in);
	printf("something within a second? "), fflush(stdout);
	int ready = select(1, &in, NULL, NULL, &second);
	printf("select %d %d\n", ready, FD_ISSET(0, &in) != 0);
	printf("poll without waiting %d\n", poll(&console, 1, 0));
	printf("poll until it comes "), fflush(stdout);
	printf("%d\n", poll(&console, 1, -1));
	while (fgets(line, sizeof line, stdin)) printf("a line of %zu: %s", strlen(line), line);
	printf("end of the input\n");
	return 0;
}
