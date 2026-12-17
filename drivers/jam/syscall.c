// System calls that CoreVM does not answer. Everything else goes to the host.
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <time.h>
#include "corevm_guest.h"
#include "internal.h"
#include "jam.h"

POLKAVM_IMPORT(long, pvm_syscall, long, long, long, long, long, long, long)

#define SECOND 1000000000ull
#define EPOCH 1767225600ull  // the virtual clock starts on 2026-01-01

static long get_time(clockid_t clock, struct timespec *t) {
	uint64_t ns = jam_clock_ns();
	t->tv_sec = ns / SECOND + (clock == CLOCK_REALTIME ? EPOCH : 0);
	t->tv_nsec = ns % SECOND;
	return 0;
}

long jam_duration(const struct timespec *t, uint64_t *ns) {
	if (!t) return -EFAULT;
	if (t->tv_sec < 0 || (uint64_t)t->tv_nsec >= SECOND) return -EINVAL;
	*ns = (uint64_t)t->tv_sec > (UINT64_MAX - t->tv_nsec) / SECOND ? UINT64_MAX : t->tv_sec * SECOND + t->tv_nsec;
	return 0;
}

static long sleep_for(const struct timespec *t) {
	uint64_t ns;
	long error = jam_duration(t, &ns);
	return error ? error : jam_sleep(ns);
}

static long sleep_until(clockid_t clock, const struct timespec *t) {
	uint64_t ns;
	long error = jam_duration(t, &ns);
	if (error) return error;
	uint64_t now = jam_clock_ns();
	if (clock == CLOCK_REALTIME) ns = ns > EPOCH * SECOND ? ns - EPOCH * SECOND : 0;
	return ns > now ? jam_sleep(ns - now) : 0;
}

// There is no source of chance on JAM: the same run has the same "random" numbers.
static long random_bytes(uint8_t *buffer, size_t size) {
	static uint64_t state = 0x9e3779b97f4a7c15;
	for (size_t i = 0; i < size; i++) {
		state ^= state << 13, state ^= state >> 7, state ^= state << 17;
		buffer[i] = state >> 32;
	}
	return size;
}

// A file is copied, so one that is mapped to be changed cannot be
static long map(size_t size, int protection, int flags, long fd, size_t offset) {
	if (!size || flags & (MAP_FIXED | MAP_FIXED_NOREPLACE)) return -EINVAL;
	bool is_file = !(flags & MAP_ANONYMOUS);
	if (is_file && flags & MAP_SHARED && protection & PROT_WRITE) return -ENODEV;
	void *address = corevm_alloc(size);
	if (!address) return -ENOMEM;
	long error = is_file ? jam_files_map(address, size, fd, offset) : 0;
	if (!error) return (long)address;
	corevm_free(address, size);
	return error;
}

// jam-link writes the right number here
__attribute__((used)) const volatile uint32_t jam_stack_size = 1 << 20;
#define STACK_TOP 0xfffe0000ull

static long limit(int resource, struct rlimit *now) {
	rlim_t most = resource == RLIMIT_NOFILE ? JAM_MAX_OPEN : resource == RLIMIT_STACK ? jam_stack_size : RLIM_INFINITY;
	if (now) *now = (struct rlimit){most, most};
	return 0;
}

// Memory does not grow in place, and realloc copes with that. musl also asks for a page of the stack to
// grow: ENOMEM, as it is followed by another one, says that it exists. This is how it measures the stack.
static long remap(uintptr_t address) {
	return address >= STACK_TOP - jam_stack_size && address < STACK_TOP ? -ENOMEM : -ENOSYS;
}

long host_syscall(long n, long a, long b, long c, long d, long e, long f) {
	return pvm_syscall(n, a, b, c, d, e, f);
}

long jam_syscall(long n, long a, long b, long c, long d, long e, long f) {
	long result;
	const long args[] = {a, b, c, d, e, f};
	if (jam_console_syscall(n, args, &result) || jam_files_syscall(n, args, &result) || jam_threads_syscall(n, args, &result) ||
		jam_pipes_syscall(n, args, &result))
		return result;
	switch (n) {
	case SYS_clock_gettime: return get_time(a, (struct timespec *)b);
	case SYS_clock_getres:
		if (b) *(struct timespec *)b = (struct timespec){.tv_nsec = 1};
		return 0;
	case SYS_nanosleep: return sleep_for((const struct timespec *)a);
	case SYS_clock_nanosleep:
		return b & TIMER_ABSTIME ? sleep_until(a, (const struct timespec *)c) : sleep_for((const struct timespec *)c);
	case SYS_getrandom: return random_bytes((uint8_t *)a, b);
	// The only process, of the superuser
	case SYS_getpid: return 1;
	case SYS_getppid: case SYS_getuid: case SYS_geteuid: case SYS_getgid: case SYS_getegid: return 0;
	case SYS_umask: return 022;
	case SYS_sched_getaffinity:  // one processor
		if (b < 8 || b & 7) return -EINVAL;
		*(uint64_t *)c = 1;
		return 8;
	case SYS_prlimit64: return limit(b, (struct rlimit *)d);
	case SYS_mmap: return map(b, c, d, e, f);
	case SYS_mremap: return remap(a);
	case SYS_munmap:
		if (b <= 0 || (a & 4095) || (uintptr_t)a > UINT32_MAX || (size_t)b > (1ull << 32) - a) return -EINVAL;
		corevm_free((void *)a, b);
		return 0;
	default: return host_syscall(n, a, b, c, d, e, f);
	}
}
