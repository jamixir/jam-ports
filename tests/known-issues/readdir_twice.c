// Changes each file of a directory while it lists them: each must come once
#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
int main(void) {
	int listed = 0;
	DIR *d = opendir(".");
	for (struct dirent *e; (e = readdir(d));) {
		struct stat st;
		if (e->d_name[0] == '.' || stat(e->d_name, &st) || !S_ISREG(st.st_mode)) continue;
		FILE *f = fopen(e->d_name, "a");
		fputs("one line\n", f), fclose(f);
		listed++;
	}
	closedir(d);
	struct stat st;
	stat("a.txt", &st);
	printf("%d files, a.txt has %ld bytes\n", listed, (long)st.st_size);
	return 0;
}
