// A directory with more names than fit in one reading, of many lengths. argv[1] is how many there are.
// One is deleted and another one is written, so the number stays the same.
#include <dirent.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv) {
	DIR *d = opendir("many");
	struct dirent *entry;
	long middle = 0;
	int n = 0, after = 0, right = argc > 1 ? atoi(argv[1]) : 0;
	char next[256] = "";
	fclose(fopen("many/mine", "w"));
	unlink("many/1");
	rewinddir(d);
	errno = 0;
	while ((entry = readdir(d))) {
		if (++n == right / 2) middle = telldir(d);
		if (n == right / 2 + 1) strcpy(next, entry->d_name);
	}
	printf("found all of them %d, %s\n", n == right, strerror(errno));
	seekdir(d, middle);
	entry = readdir(d);
	printf("goes back to the middle %d\n", entry && !strcmp(entry->d_name, next));
	for (after = 1; readdir(d); after++) {}
	printf("and on to the end %d\n", after == n - right / 2);
	printf("cannot be removed: %s\n", rmdir("many") ? strerror(errno) : "it was");
}
