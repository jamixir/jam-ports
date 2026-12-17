// The main thread has nothing more to do, the others work
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/select.h>
#include <unistd.h>
static void *work(void *n) { usleep(1000); printf("the worker ends the program\n"); exit(0); }
int main(int argc, char **argv) {
	pthread_t t;
	pthread_create(&t, NULL, work, NULL);
	long times = 0;
	for (;;) {
		if (argc > 1 && *argv[1] == 's') select(0, NULL, NULL, NULL, NULL);
		else if (argc > 1) poll(NULL, 0, -1);
		else pause();
		if (++times == 100000) printf("pause returned 100000 times\n"), exit(1);
	}
}
