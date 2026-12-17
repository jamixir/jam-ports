// What a program can do with files. Its output must be the same on a PC, in an empty directory that
// has a.txt with "file A\n" and an empty directory d, and inside the PVM.
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static long size_of(const char *path) {
	struct stat st;
	return stat(path, &st) ? -1 : (long)st.st_size;
}

static const char *kind_of(const char *path) {
	struct stat st;
	return stat(path, &st) ? "nothing" : S_ISDIR(st.st_mode) ? "directory" : S_ISREG(st.st_mode) ? "file" : "?";
}

static void show(const char *path) {
	char line[100];
	FILE *f = fopen(path, "r");
	if (!f) {
		printf("  %s: %s\n", path, strerror(errno));
		return;
	}
	while (fgets(line, sizeof line, f)) printf("  %s: %s", path, line);
	fclose(f);
}

static int by_name(const void *a, const void *b) {
	return strcmp(*(char *const *)a, *(char *const *)b);
}

static void list(const char *path) {
	char *names[100];
	int count = 0;
	DIR *directory = opendir(path);
	if (!directory) {
		printf("  %s: %s\n", path, strerror(errno));
		return;
	}
	for (struct dirent *entry; (entry = readdir(directory));)
		if (entry->d_name[0] != '.') names[count++] = strdup(entry->d_name);
	closedir(directory);
	qsort(names, count, sizeof *names, by_name);
	printf("  %s:", path);
	for (int i = 0; i < count; i++) printf(" %s", names[i]);
	printf("\n");
}

static void write_to(const char *path, const char *text) {
	FILE *f = fopen(path, "w");
	fputs(text, f), fclose(f);
}

// Everything that can happen to a name while its file is open, and files of the host that go away
static void names(void) {
	char buffer[100] = "", *real = realpath("d/../a.txt", NULL);
	struct stat st;
	printf("a real path, %s\n", real ? strrchr(real, '/') : strerror(errno));
	list("."), list("d"), list("a.txt"), list("nowhere");

	FILE *f = tmpfile();
	fputs("temporary", f), rewind(f);
	printf("tmpfile has %s\n", fgets(buffer, sizeof buffer, f));
	fclose(f);

	write_to("d/one", "1"), write_to("d/two", "22");
	int fd = open("d/one", O_RDWR);
	printf("unlink an open file %d, then %s, and it has %zd byte\n", unlink("d/one"), kind_of("d/one"), read(fd, buffer, 10));
	write_to("d/one", "another"), write(fd, "more", 4), fstat(fd, &st), close(fd);
	printf("it ended with %ld bytes, and the new one has %ld\n", (long)st.st_size, size_of("d/one"));
	list("d");
	printf("rename over another %d, size %ld\n", rename("d/two", "d/one"), size_of("d/one"));
	printf("rmdir %d %s\n", rmdir("d"), strerror(errno) == strerror(ENOTEMPTY) ? "because it is not empty" : strerror(errno));
	printf("unlink a directory: %s, rmdir a file: %d\n", unlink("d") ? "no" : "yes", rmdir("a.txt"));
	printf("remove %d %d, then d is %s\n", remove("d/one"), remove("d"), kind_of("d"));
	printf("rename a.txt %d, then ", rename("a.txt", "b.txt"));
	list(".");
	show("b.txt"), show("a.txt");
	printf("new a.txt %d\n", open("a.txt", O_CREAT | O_EXCL | O_WRONLY, 0644) >= 0);
	list(".");
}

static void positions(void) {
	char buffer[100] = "";
	int fd = open("p", O_RDWR | O_CREAT | O_TRUNC, 0644);
	pwrite(fd, "0123456789", 10, 0), pwrite(fd, "end", 3, 5000);
	printf("pread %zd", pread(fd, buffer, 4, 3)), printf(" %s, size %ld, position %ld\n", buffer, size_of("p"), (long)lseek(fd, 0, SEEK_CUR));
	const char *map = mmap(NULL, 5003, PROT_READ, MAP_PRIVATE, fd, 0);
	close(fd);
	printf("mapped: %.3s %.3s, and %d zeros\n", map, map + 5000, map[10] == 0 && map[4999] == 0);
	munmap((void *)map, 5003);
	fd = open("b.txt", O_RDONLY), map = mmap(NULL, 7, PROT_READ, MAP_SHARED, fd, 0);
	printf("mapped: %.6s\n", map);
	printf("write to a file open for reading: %zd %s\n", write(fd, "x", 1), strerror(errno));
	close(fd);
	int here = open(".", O_RDONLY | O_DIRECTORY);
	mkdirat(here, "sub", 0755), fd = openat(here, "sub/x", O_CREAT | O_WRONLY, 0644), close(fd);
	printf("with a directory's number: %s, unlinkat %d\n", kind_of("sub/x"), unlinkat(here, "sub/x", 0) | unlinkat(here, "sub", AT_REMOVEDIR));
	close(here);
	printf("append: ");
	fd = open("p", O_WRONLY | O_APPEND), lseek(fd, 0, SEEK_SET), write(fd, "!", 1);
	printf("size %ld, flags %d\n", size_of("p"), (fcntl(fd, F_GETFL) & (O_ACCMODE | O_APPEND)) == (O_WRONLY | O_APPEND));
	close(fd), unlink("p");
}

int main(void) {
	struct stat st;
	char buffer[10000];
	FILE *f = fopen("a.txt", "r");
	printf("fstat %d, a %s of %ld bytes\n", fstat(fileno(f), &st), S_ISREG(st.st_mode) ? "file" : "?", (long)st.st_size);
	printf("read %zu bytes, end of file %d\n", fread(buffer, 1, sizeof buffer, f), feof(f) != 0);
	fclose(f);

	printf("mkdir %d, again %d %s\n", mkdir("save", 0755), mkdir("save", 0755), strerror(errno));
	printf("save is a %s, d is a %s, a.txt is a %s\n", kind_of("save"), kind_of("d"), kind_of("a.txt"));
	f = fopen("save/new.txt", "w"), fprintf(f, "hello %d\n", 42), fclose(f);
	f = fopen("./save/../save/new.txt", "a"), fputs("more\n", f), fclose(f);
	show("save/new.txt");
	printf("size %ld, readable %d\n", size_of("save/new.txt"), access("save/new.txt", R_OK) == 0);

	printf("chdir %d\n", chdir("save"));
	show("new.txt");
	show("../a.txt");
	printf("chdir to nowhere: %d %s, and back: %d\n", chdir("nowhere"), strerror(errno), chdir(".."));

	f = fopen("a.txt", "r+"), fseek(f, 5, SEEK_SET), fputs("B\n", f), fclose(f);
	show("a.txt");
	printf("rename %d, sizes %ld and %ld\n", rename("save/new.txt", "z.txt"), size_of("save/new.txt"), size_of("z.txt"));
	printf("unlink %d, then %s\n", unlink("z.txt"), kind_of("z.txt"));
	show("missing");
	printf("exclusive: %d %s\n", open("a.txt", O_CREAT | O_EXCL | O_WRONLY, 0644), strerror(errno));

	f = fopen("big", "w+");
	for (int i = 0; i < 20000; i++) fprintf(f, "%d,", i);
	long sum = 0, count = 0, value;
	rewind(f);
	while (fscanf(f, "%ld,", &value) == 1) sum += value, count++;
	printf("%ld numbers, sum %ld, %ld bytes\n", count, sum, ftell(f));
	printf("truncate %d, %ld bytes\n", ftruncate(fileno(f), 5), size_of("big"));
	fclose(f);
	unlink("big"), rmdir("save");
	names();
	positions();
	return 0;
}
