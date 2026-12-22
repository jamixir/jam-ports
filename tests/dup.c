// Several numbers for the same open file: they share its position
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
	char text[20] = "";
	int file = open("a.txt", O_RDONLY), other = dup(file), high = fcntl(file, F_DUPFD, 40);
	printf("higher %d, 40 or more %d\n", other > file, high >= 40);
	read(file, text, 2), read(other, text + 2, 2), read(high, text + 4, 2);
	printf("%s\n", text);
	close(file), close(high);
	printf("still open %d\n", (int)lseek(other, 0, SEEK_SET));
	int new = open("new.txt", O_RDWR | O_CREAT | O_TRUNC, 0600);
	printf("over another one %d\n", dup2(new, other) == other);
	write(new, "one ", 4), write(other, "two", 3);
	close(new);
	lseek(other, 0, SEEK_SET);
	memset(text, 0, sizeof text);
	read(other, text, sizeof text - 1);
	printf("%s\n", text);
	printf("the same %d\n", dup2(other, other) == other);
	close(other);
	printf("closed %d", read(other, text, 1) < 0);
	printf(" %d\n", errno == EBADF);
	printf("no such number %d\n", dup(99) < 0 && errno == EBADF);

	// A directory that is read through a copy of its number
	int names = 0, directory = open("d", O_RDONLY | O_DIRECTORY);
	close(openat(directory, "x", O_CREAT | O_WRONLY, 0600)), close(openat(directory, "y", O_CREAT | O_WRONLY, 0600));
	close(directory), directory = open("d", O_RDONLY | O_DIRECTORY);  // btrfs does not list files newer than the open
	DIR *d = fdopendir(dup(directory));
	for (struct dirent *e; (e = readdir(d));) names += e->d_name[0] != '.';
	closedir(d);
	printf("%d names\n", names);
	printf("unlinkat %d %d\n", unlinkat(directory, "x", 0), unlinkat(directory, "y", 0));
	close(directory);
	printf("the directory is empty %d\n", rmdir("d"));

	// A pipe ends when the last number of its writer is closed
	int p[2];
	pipe(p);
	int writer = dup(p[1]);
	close(p[1]);
	printf("write %d\n", (int)write(writer, "abc", 3));
	close(writer);
	printf("read %d", (int)read(p[0], text, 10));
	printf(" and the end %d\n", (int)read(p[0], text, 10));
}
