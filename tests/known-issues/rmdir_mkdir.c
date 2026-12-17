// Empties and recreates a directory that came with the program
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void) {
	struct stat st;
	printf("unlink %d, rmdir %d\n", unlink("d/x.txt"), rmdir("d"));
	printf("mkdir %d\n", mkdir("d", 0755));
	errno = 0;
	printf("stat %d %s\n", stat("d", &st), strerror(errno));
	errno = 0;
	printf("opendir %d %s\n", opendir("d") != NULL, strerror(errno));
	printf("mkdir again %d\n", mkdir("d", 0755));
	printf("unlink file %d, mkdir with its name %d, ", unlink("a.txt"), mkdir("a.txt", 0755));
	printf("stat %d\n", stat("a.txt", &st));
	return 0;
}
