// Is it the same file? cp, tar, SQLite and samefile() compare st_dev and st_ino
#include <dirent.h>
#include <fcntl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
int main(void) {
	struct stat host, mine;
	stat("a.txt", &host);
	int same = 0;
	for (int i = 0; i < 10; i++) {
		char name[] = {'m', '0' + i, 0};
		close(open(name, O_CREAT | O_WRONLY, 0644));
		stat(name, &mine);
		if (mine.st_ino == host.st_ino && mine.st_dev == host.st_dev) printf("%s is the same file as a.txt\n", name), same++;
	}
	printf("%d new files are the same file as a.txt\n", same);
	struct stat before, after;
	stat("b.txt", &before);
	close(open("b.txt", O_WRONLY));
	stat("b.txt", &after);
	printf("b.txt has %s inode after it was open for writing\n", before.st_ino == after.st_ino ? "the same" : "another");
	DIR *d = opendir(".");
	for (struct dirent *e; (e = readdir(d));) fprintf(stderr, "%s type %d ino %ld off %ld reclen %d\n", e->d_name, e->d_type, (long)e->d_ino, (long)telldir(d), e->d_reclen);
	return 0;
}
