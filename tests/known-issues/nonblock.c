// The two usual ways to look for a key without waiting. Nobody types anything.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
int main(int argc, char **argv) {
	char key = 0;
	long got;
	struct termios t;
	setvbuf(stdout, NULL, _IONBF, 0);
	memset(&t, 0xaa, sizeof t);
	int r = tcgetattr(0, &t);
	if (!r) printf("VEOF %d, VMIN %d, VINTR %d\n", t.c_cc[VEOF], t.c_cc[VMIN], t.c_cc[VINTR]);
	int waiting = -1;
	r = ioctl(0, FIONREAD, &waiting);
	printf("FIONREAD %d, %d bytes\n", r, waiting);
	printf("F_SETFL %d, ", fcntl(0, F_SETFL, fcntl(0, F_GETFL) | O_NONBLOCK));
	printf("O_NONBLOCK is %s\n", fcntl(0, F_GETFL) & O_NONBLOCK ? "on" : "off");
	if (argc == 1) {
		errno = 0, got = read(0, &key, 1);
		printf("read without waiting: %ld %s\n", got, strerror(errno));
	} else {
		fcntl(0, F_SETFL, 0);
		t.c_lflag &= ~(ICANON | ECHO), t.c_cc[VMIN] = 0, t.c_cc[VTIME] = 0;
		tcsetattr(0, TCSANOW, &t);
		got = read(0, &key, 1);
		printf("read with VMIN = 0: %ld\n", got);
	}
	printf("the game goes on\n");
	return 0;
}
