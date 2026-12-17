// What programs get from the calls that nobody lists
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/random.h>
#include <sys/resource.h>
#include <sys/sendfile.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/sysinfo.h>
#include <sys/time.h>
#include <sys/times.h>
#include <sys/uio.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#define TRY(x) do { errno = 0; long r_ = (long)(x); printf("%-62s %ld %s\n", #x, r_, r_ < 0 ? strerror(errno) : ""); fflush(stdout); } while (0)
static volatile int signals;
static void handler(int s) { signals++; }
int main(void) {
	char b[100] = "";
	struct iovec v = {b, 5};
	struct utsname u;
	struct sysinfo si;
	struct statvfs vfs;
	struct rusage ru;
	struct tms tms;
	struct timespec ts;
	struct sigaction sa, old;
	struct itimerval it = {{0, 0}, {0, 1000}};
	struct stat st;
	cpu_set_t cpus;
	sigset_t set, oldset;
	int fd = open("a.txt", O_RDWR), other = open("b.txt", O_RDWR), p[2];
	TRY(preadv(fd, &v, 1, 0));
	TRY(pwritev(fd, &v, 1, 0));
	TRY(sendfile(other, fd, NULL, 5));
	TRY(copy_file_range(fd, NULL, other, NULL, 5, 0));
	TRY(posix_fallocate(fd, 0, 1000));
	TRY(posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL));
	TRY(flock(fd, LOCK_EX));
	TRY(lockf(fd, F_LOCK, 0));
	TRY(lockf(fd, F_TEST, 0));
	TRY(statvfs("/", &vfs));
	TRY(uname(&u));
	TRY(sysinfo(&si));
	TRY(getrusage(RUSAGE_SELF, &ru));
	TRY(times(&tms));
	TRY(clock_getres(CLOCK_MONOTONIC, &ts));
	TRY(clock_gettime(1234, &ts));
	TRY(clock());
	TRY(sched_getaffinity(0, sizeof cpus, &cpus));
	TRY(sysconf(_SC_NPROCESSORS_ONLN));
	TRY(sysconf(_SC_PHYS_PAGES));
	TRY(sysconf(_SC_OPEN_MAX));
	TRY(sysconf(_SC_PAGESIZE));
	memset(&sa, 0, sizeof sa), sa.sa_handler = handler;
	TRY(sigaction(SIGUSR1, &sa, NULL));
	TRY(sigaction(SIGUSR1, NULL, &old));
	printf("the handler is %s\n", old.sa_handler == handler ? "there" : "lost");
	TRY(signal(SIGINT, handler) == SIG_ERR);
	TRY(raise(SIGUSR1));
	printf("the handler ran %d times\n", signals); fflush(stdout);
	TRY(kill(getpid(), SIGUSR1));
	TRY(kill(getpid(), 0));
	TRY(alarm(1));
	TRY(setitimer(ITIMER_REAL, &it, NULL));
	sigemptyset(&set), sigaddset(&set, SIGUSR1);
	TRY(sigprocmask(SIG_BLOCK, &set, NULL));
	TRY(sigprocmask(SIG_BLOCK, NULL, &oldset));
	printf("SIGUSR1 is %s\n", sigismember(&oldset, SIGUSR1) ? "blocked" : "not blocked");
	TRY(sigpending(&oldset));
	TRY(pipe(p));
	TRY(system(NULL));
	TRY(system("true"));
	TRY(popen("true", "r") != NULL);
	TRY(fork());
	TRY(wait(NULL));
	TRY(execl("/bin/true", "true", NULL));
	TRY(getpgrp());
	TRY(getsid(0));
	TRY(setsid());
	TRY(setuid(0));
	TRY(umask(077));
	TRY(umask(022));
	TRY(mkfifo("fifo", 0600));
	TRY(chmod("a.txt", 0600));
	TRY(stat("a.txt", &st));
	printf("mode %o\n", st.st_mode & 0777);
	struct timespec times_[2] = {{1000, 0}, {2000, 0}};
	TRY(utimensat(AT_FDCWD, "a.txt", times_, 0));
	TRY(stat("a.txt", &st));
	printf("modified %ld\n", (long)st.st_mtime);
	TRY(futimens(fd, times_));
	TRY(sync_file_range(fd, 0, 0, 0));
	TRY(syncfs(fd));
	TRY(getrandom(b, 10, 0));
	TRY(getloadavg((double[3]){0}, 3));
	TRY(mlock(b, 10));
	TRY(nice(0));
	TRY(getpriority(PRIO_PROCESS, 0));
	TRY(gethostname(b, 100));
	TRY(getgroups(0, NULL));
	TRY(memfd_create("x", 0));
	TRY(readlink("/proc/self/exe", b, 100));
	TRY(isatty(fd));
	TRY(ttyname(0) != NULL);
	return 0;
}
