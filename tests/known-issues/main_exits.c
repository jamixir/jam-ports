#include <pthread.h>
#include <stdio.h>
#include <unistd.h>
static void *work(void *n) { usleep(1000 * *(int *)n); printf("thread %d done\n", *(int *)n); return NULL; }
int main(void) {
	static int n[] = {1, 2};
	pthread_t t;
	for (int i = 0; i < 2; i++) pthread_create(&t, NULL, work, &n[i]);
	printf("main ends, the others go on\n");
	pthread_exit(NULL);
}
