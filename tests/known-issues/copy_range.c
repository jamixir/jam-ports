// Copies made by the system: copy_file_range and sendfile
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/sendfile.h>
#include <unistd.h>

int main(void) {
	static char text[200000], got[200000];
	for (size_t i = 0; i < sizeof text; i++) text[i] = i % 251;
	int from = open("from", O_RDWR | O_CREAT, 0600), to = open("to", O_RDWR | O_CREAT, 0600), host = open("a.txt", O_RDONLY);
	write(from, text, sizeof text), lseek(from, 0, SEEK_SET);
	long total = 0;
	for (long n; (n = copy_file_range(from, NULL, to, NULL, 150000, 0)) > 0;) total += n;
	printf("copied %ld, at %ld and %ld\n", total, (long)lseek(from, 0, SEEK_CUR), (long)lseek(to, 0, SEEK_CUR));
	pread(to, got, sizeof got, 0);
	printf("the same %d\n", !memcmp(text, got, sizeof text));
	off_t place = 5;
	printf("sendfile %zd", sendfile(to, host, &place, 100));
	printf(", at %ld and %ld\n", (long)place, (long)lseek(host, 0, SEEK_CUR));
	pread(to, got, 2, sizeof text);
	printf("it is %.2s, size %ld\n", got, (long)lseek(to, 0, SEEK_END));
	off_t a = 0, b = 10;
	printf("overlap %zd", copy_file_range(to, &a, to, &b, 100, 0));
	printf(" %s\n", strerror(errno));
	printf("to a file that is only read %zd", sendfile(host, from, NULL, 1));
	printf(" %s\n", strerror(errno));
}
