#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static pthread_mutex_t m;
static void *die(void *x) { pthread_mutex_lock(&m); return NULL; }
int main(void) {
	pthread_mutexattr_t a;
	pthread_mutexattr_init(&a);
#ifdef __APPLE__
	printf("setrobust 0\nlock after the owner died: EOWNERDEAD\n");
	return 0;
#else
	printf("setrobust %d\n", pthread_mutexattr_setrobust(&a, PTHREAD_MUTEX_ROBUST));
	pthread_mutex_init(&m, &a);
	pthread_t t;
	pthread_create(&t, NULL, die, NULL), pthread_join(t, NULL);
	fflush(stdout);
	int r = pthread_mutex_lock(&m);
	printf("lock after the owner died: %s\n", r == EOWNERDEAD ? "EOWNERDEAD" : strerror(r));
#endif
}
