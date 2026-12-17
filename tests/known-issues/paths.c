#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#define TRY(x) do { errno = 0; long r = (x); printf("%-50s %s %s\n", #x, r < 0 ? "-1" : "ok", r < 0 ? strerror(errno) : ""); } while (0)
int main(void) {
	struct stat st;
	char name[600], path[5000];
	TRY(open("a.txt/", O_RDONLY));
	TRY(stat("a.txt/", &st));
	TRY(open("new1/", O_CREAT | O_WRONLY, 0644));
	TRY(open("a.txt/x", O_CREAT | O_WRONLY, 0644));
	TRY(open("nowhere/x", O_CREAT | O_WRONLY, 0644));
	TRY(mkdir("nowhere2/x", 0755));
	TRY(mkdir("a.txt/x2", 0755));
	TRY(open("nowhere3/../a.txt", O_RDONLY));
	TRY(open("a.txt/../a.txt", O_RDONLY));
	TRY(open("a.txt/.", O_RDONLY));
	TRY(open(".//d///x.txt", O_RDONLY));
	TRY(stat("//d//", &st) & 0);
	TRY(open("", O_RDONLY));
	TRY(mkdir("d/", 0755));
	TRY(mkdir("e/", 0755));
	TRY(rmdir("e/"));
	TRY(rename("a.txt", "nowhere4/a.txt"));
	TRY(rename("a.txt", "d"));
	TRY(rename("missing", "z"));
	TRY(rmdir("."));
	TRY(unlink("d"));
	TRY(access("a.txt", X_OK));
	TRY(open("a.txt", O_RDONLY | O_DIRECTORY));
	TRY(open("d", O_WRONLY));
	TRY(open("d", O_CREAT | O_RDONLY, 0644));
	memset(name, 'n', sizeof name), name[256] = 0;
	TRY(open(name, O_CREAT | O_WRONLY, 0644));
	name[255] = 0;
	TRY(open(name, O_CREAT | O_WRONLY, 0644));
	for (int i = 0; i < 2500; i++) path[2 * i] = '.', path[2 * i + 1] = '/';
	path[4998] = 0;
	TRY(stat(path, &st));
	TRY(chdir("a.txt"));
	TRY(link("b.txt", "hard"));
	TRY(symlink("b.txt", "soft"));
	TRY(truncate("a.txt", -1));
	TRY(truncate("missing", 1));
	TRY(truncate("d", 1));
	int dir = open("d", O_RDONLY), file = open("b.txt", O_RDONLY), w = open("w", O_CREAT | O_WRONLY, 0644), rw = open("w", O_RDWR);
	write(rw, "12345", 5);
	TRY(read(dir, name, 5));
	TRY(write(dir, name, 5));
	TRY(read(w, name, 5));
	TRY(ftruncate(file, 1));
	TRY(ftruncate(rw, -1));
	TRY(lseek(file, -1, SEEK_SET));
	TRY(lseek(file, 0, 99));
	TRY(lseek(file, 100, SEEK_SET));
	TRY(read(file, name, 5));
	TRY(openat(file, "x", O_RDONLY));
	TRY(fchdir(dir));
	TRY(close(999));
	TRY(fsync(999));
	TRY(dup(file));
	TRY(dup2(file, 20));
	int ro = open("w", O_RDONLY);
	TRY(ftruncate(ro, 0));
	printf("w has %d bytes\n", stat("w", &st) ? -1 : (int)st.st_size);
	return 0;
}
