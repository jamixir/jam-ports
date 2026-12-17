// Rust waits on a futex with FUTEX_WAIT_BITSET, whose limit is a time of the clock and not a duration.
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

#define WAIT_BITSET 9
#define WAKE 1

static int word;

static long wait_until(const struct timespec *until) {
	return syscall(SYS_futex, &word, WAIT_BITSET, 0, until, 0, ~0u);
}

static void *waker(void *argument) {
	usleep(1000);
	word = 1;
	syscall(SYS_futex, &word, WAKE, 1);
	return argument;
}

int main(void) {
	struct timespec start, until, end;
	sleep(5);  // so that a time of the clock is not close to a duration
	clock_gettime(CLOCK_MONOTONIC, &start);
	until = start;
	until.tv_sec++;
	long result = wait_until(&until);
	int error = errno;
	clock_gettime(CLOCK_MONOTONIC, &end);
	printf("timed out %d after %ld s\n", result == -1 && error == ETIMEDOUT, (long)(end.tv_sec - start.tv_sec));
	printf("past %d\n", wait_until(&start) == -1 && errno == ETIMEDOUT);

	pthread_t thread;
	pthread_create(&thread, NULL, waker, NULL);
	while (!word) wait_until(NULL);
	pthread_join(thread, NULL);
	puts("woken");
	return 0;
}
