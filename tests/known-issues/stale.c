// A file that came with the program, open for reading while the program writes to it
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void) {
	char b[100] = "";
	struct stat st;
	int in = open("a.txt", O_RDONLY), out = open("a.txt", O_WRONLY | O_APPEND);
	write(out, "more\n", 5);
	long got = read(in, b, sizeof b);
	fstat(in, &st);
	printf("read %ld bytes, size %ld, \"%s\"\n", got, (long)st.st_size, b);
	// and with stdio
	FILE *r = fopen("b.txt", "r"), *w = fopen("b.txt", "r+");
	fputs("FILE", w), fflush(w);
	printf("%s", fgets(b, sizeof b, r));
	return 0;
}
