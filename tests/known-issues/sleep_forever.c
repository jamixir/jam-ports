// Very long times must not end at once
#include <errno.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
static void *work(void *x) { usleep(1000); printf("the other thread ends the program\n"); exit(0); }
int main(int argc, char **argv) {
	pthread_t t;
	int kind = argc > 1 ? atoi(argv[1]) : 0;
	struct timespec forever = {LONG_MAX, 999999999}, bad = {0, 1000000000}, negative = {-1, 0};
	errno = 0;
	if (!kind) {
		printf("tv_nsec too big: %d %s\n", nanosleep(&bad, NULL), strerror(errno)), errno = 0;
		printf("negative: %d %s\n", nanosleep(&negative, NULL), strerror(errno));
	}
	fflush(stdout);
	pthread_create(&t, NULL, work, NULL);
	if (kind == 0) nanosleep(&forever, NULL);
	if (kind == 1) {
		pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
		pthread_cond_t c = PTHREAD_COND_INITIALIZER;
		pthread_mutex_lock(&m);
		printf("cond_timedwait %s\n", strerror(pthread_cond_timedwait(&c, &m, &forever)));
	}
	if (kind == 2) sleep(UINT_MAX);
	printf("it ended: wrong\n");
	return 0;
}
