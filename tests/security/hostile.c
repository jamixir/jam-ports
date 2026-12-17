// For tests/security.sh: what a program could try against the machine that runs it.
#include <corevm_guest.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/uio.h>
#include <unistd.h>

// Straight to the host, without the drivers
POLKAVM_IMPORT(long, pvm_syscall, long, long, long, long, long, long, long)

static void video(int width, int height, int rate) {
	struct CoreVmVideoMode mode = {.width = width, .height = height, .refresh_rate = rate};
	corevm_video_mode(&mode);
}

int main(int argc, char **argv) {
	const char *what = argc > 1 ? argv[1] : "";
	size_t large = 100 << 20;
	char *buffer = malloc(large);
	if (!strcmp(what, "getdents")) pvm_syscall(61, 3, (long)buffer, -1, 0, 0, 0);
	if (!strcmp(what, "getdents62")) pvm_syscall(61, 3, (long)buffer, 1L << 62, 0, 0, 0);
	if (!strcmp(what, "writev")) {
		struct iovec parts[4] = {{buffer, large}, {buffer, large}, {buffer, large}, {buffer, large}};
		pvm_syscall(66, 1, (long)parts, 4, 0, 0, 0);
	}
	if (!strcmp(what, "console")) corevm_yield_console_data(COREVM_STDOUT, buffer, large);
	if (!strcmp(what, "large_video")) video(4096, 4096, 30);
	if (!strcmp(what, "fast_video")) video(64, 64, 1000);
	if (!strcmp(what, "slow_audio")) {
		struct CoreVmAudioMode mode = {.sample_rate = 1, .channels = 1, .sample_format = COREVM_AUDIO_S16LE};
		corevm_audio_mode(&mode);
	}
	if (!strcmp(what, "read")) {
		int file = open("a.txt", O_RDONLY);
		printf("read %ld bytes\n", (long)read(file, buffer, large));
	}
	puts("the end");
	return 0;
}
