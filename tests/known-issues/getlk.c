// Is there a lock? There is one process, so never: F_GETLK must answer F_UNLCK
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
int main(void) {
	int fd = open("a.txt", O_RDWR);
	struct flock lock = {.l_type = F_WRLCK, .l_whence = SEEK_SET, .l_start = 0, .l_len = 1};
	int result = fcntl(fd, F_GETLK, &lock);
	printf("F_GETLK %d: %s\n", result, lock.l_type == F_UNLCK ? "free" : "somebody has it");
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	printf("F_GETFD %d\n", fcntl(fd, F_GETFD));
	errno = 0;
	printf("a command that does not exist: %d\n", fcntl(fd, 9999));
	return 0;
}
