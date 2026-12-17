// Dispositions belong to the process. Masks and pending signals belong to the receiving thread.
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <unistd.h>

static volatile sig_atomic_t count;
static void handle(int sig) { if (sig == SIGUSR1) count++; }

static void *wait_for_signal(void *unused) {
	assert(pause() == -1 && errno == EINTR);
	assert(count == 3);
	return NULL;
}

static void *sleeping(void *unused) {
	usleep(1000000);
	return NULL;
}

int main(void) {
	struct sigaction set = {.sa_handler = handle}, old;
	assert(!sigaction(SIGUSR1, &set, NULL));
	assert(!sigaction(SIGUSR1, NULL, &old) && old.sa_handler == handle);
	assert(!raise(SIGUSR1) && count == 1);
	sigset_t mask, pending;
	sigemptyset(&mask);
	sigaddset(&mask, SIGUSR1);
	assert(!sigprocmask(SIG_BLOCK, &mask, NULL));
	assert(!kill(getpid(), SIGUSR1) && count == 1);
	assert(!sigpending(&pending) && sigismember(&pending, SIGUSR1));
	assert(!sigprocmask(SIG_UNBLOCK, &mask, NULL) && count == 2);
	pthread_t t;
	assert(!pthread_create(&t, NULL, wait_for_signal, NULL));
	usleep(1000);
	assert(!pthread_kill(t, SIGUSR1));
	assert(!pthread_join(t, NULL));
	assert(!pthread_create(&t, NULL, sleeping, NULL));
	usleep(1000);
	void *result;
	assert(!pthread_cancel(t));
	assert(!pthread_join(t, &result) && result == PTHREAD_CANCELED);
	puts("signals and deferred cancellation ok");
}
