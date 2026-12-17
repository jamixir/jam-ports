// telldir and seekdir: back to a place in the middle
#include <dirent.h>
#include <stdio.h>
#include <string.h>
int main(void) {
	DIR *d = opendir(".");
	char names[10][50];
	long places[10];
	int count = 0;
	for (struct dirent *e; (e = readdir(d)) && count < 10;) strcpy(names[count], e->d_name), places[count++] = telldir(d);
	seekdir(d, places[count - 2]);  // before the last one
	struct dirent *e = readdir(d);
	printf("after seekdir: %s\n", e && !strcmp(e->d_name, names[count - 1]) ? "the last one, right" : e ? "another one, wrong" : "nothing, wrong");
	int rest = 0;
	while (readdir(d)) rest++;
	printf("%d more\n", rest);
	return 0;
}
