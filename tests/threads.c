// Threads: the output must be the same on a PC and inside the PVM.
#include <errno.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define ITEMS 1000

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t changed = PTHREAD_COND_INITIALIZER;
static int queue[4], waiting, done;
static long sum;
static _Thread_local int mine = 7;

static void *produce(void *from) {
	for (int i = 0; i < ITEMS; i++) {
		pthread_mutex_lock(&lock);
		while (waiting == 4) pthread_cond_wait(&changed, &lock);
		queue[waiting++] = *(int *)from + i;
		pthread_cond_broadcast(&changed);
		pthread_mutex_unlock(&lock);
	}
	return from;
}

static void *consume(void *unused) {
	long count = 0;
	for (;;) {
		pthread_mutex_lock(&lock);
		while (!waiting && !done) pthread_cond_wait(&changed, &lock);
		if (!waiting) break;
		sum += queue[--waiting], count++;
		pthread_cond_broadcast(&changed);
		pthread_mutex_unlock(&lock);
	}
	pthread_mutex_unlock(&lock);
	return (void *)count;
}

static void *say_later(void *ms) {
	usleep(*(int *)ms * 1000);
	printf("after %d ms\n", *(int *)ms);
	return NULL;
}

static int *errno_of_main;

static void *add_to_mine(void *n) {
	mine += *(int *)n;
	usleep(1000);
	return (void *)(long)(mine == 7 + *(int *)n && &errno != errno_of_main);
}

static void *end_early(void *unused) {
	pthread_exit("left");
}

static pthread_once_t once = PTHREAD_ONCE_INIT;
static void only_once(void) { printf("once\n"); }
static void destroy(void *value) { printf("key destroyed: %s\n", (char *)value); }
static pthread_key_t key;

static void *use_key(void *value) {
	pthread_once(&once, only_once), pthread_once(&once, only_once);
	pthread_setspecific(key, value);
	return pthread_getspecific(key);
}

static long ms_since(const struct timespec *start) {
	struct timespec now;
	clock_gettime(CLOCK_REALTIME, &now);
	return (now.tv_sec - start->tv_sec) * 1000 + (now.tv_nsec - start->tv_nsec) / 1000000;
}

int main(void) {
	pthread_t t[4];
	void *result, *counts[2];
	int from[] = {0, 1000000}, delays[] = {300, 100, 200}, numbers[] = {1, 2, 3};

	for (int i = 0; i < 2; i++) pthread_create(&t[i], NULL, produce, &from[i]), pthread_create(&t[i + 2], NULL, consume, NULL);
	for (int i = 0; i < 2; i++) pthread_join(t[i], NULL);
	pthread_mutex_lock(&lock), done = 1, pthread_cond_broadcast(&changed), pthread_mutex_unlock(&lock);
	for (int i = 0; i < 2; i++) pthread_join(t[i + 2], &counts[i]);
	printf("%ld items, sum %ld\n", (long)counts[0] + (long)counts[1], sum);

	for (int i = 0; i < 3; i++) pthread_create(&t[i], NULL, say_later, &delays[i]);
	for (int i = 0; i < 3; i++) pthread_join(t[i], NULL);

	int right = 0;
	errno_of_main = &errno;
	for (int i = 0; i < 3; i++) pthread_create(&t[i], NULL, add_to_mine, &numbers[i]);
	for (int i = 0; i < 3; i++) pthread_join(t[i], &result), right += (long)result;
	printf("%d threads with their own variable and errno, here it is %d\n", right, mine);

	pthread_create(&t[0], NULL, end_early, NULL), pthread_join(t[0], &result);
	printf("%s early\n", (char *)result);

	pthread_key_create(&key, destroy);
	pthread_create(&t[0], NULL, use_key, "value"), pthread_join(t[0], &result);
	printf("key had %s\n", (char *)result);

	struct timespec start, limit;
	clock_gettime(CLOCK_REALTIME, &start);
	limit = start, limit.tv_nsec += 250000000;
	if (limit.tv_nsec >= 1000000000) limit.tv_nsec -= 1000000000, limit.tv_sec++;
	pthread_mutex_lock(&lock);
	int error = pthread_cond_timedwait(&changed, &lock, &limit);
	long waited = ms_since(&start);
	printf("waited, %s, %s\n", error == ETIMEDOUT ? "timed out" : strerror(error), waited >= 249 && waited < 350 ? "about 250 ms" : "a wrong time");
	pthread_mutex_unlock(&lock);

	// Many threads that nobody joins: their stacks must be freed
	pthread_attr_t detached;
	pthread_attr_init(&detached), pthread_attr_setdetachstate(&detached, PTHREAD_CREATE_DETACHED);
	int failures = 0;
	for (int i = 0; i < 500; i++) failures += pthread_create(&t[0], &detached, end_early, NULL) != 0, usleep(100);
	printf("500 detached threads, %d failures\n", failures);
	return 0;
}
