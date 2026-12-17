// Threads. One of them runs until it has to wait, and then another one does. When all of them wait,
// time moves to the first moment at which one has something to do.
#define _GNU_SOURCE
#include <errno.h>
#include <sched.h>
#include <setjmp.h>
#include <signal.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include "corevm_guest.h"
#include "internal.h"

#define SIGCANCEL 33  // musl internal signal
#define NEVER UINT64_MAX

// A futex is an address where threads wait until another one wakes them: libc makes mutexes,
// conditions and joins out of them.
// Rust waits with the BITSET kind, until a time and not for one. Its mask always has every bit.
enum { FUTEX_WAIT = 0, FUTEX_WAKE = 1, FUTEX_REQUEUE = 3, FUTEX_WAIT_BITSET = 9, FUTEX_OPERATION = 127 };

struct thread {
	struct thread *next, *previous;  // all of them, in a ring
	jmp_buf context;
	void *pointer;                   // what libc knows about it
	int id;
	int (*function)(void *);
	void *argument;
	void *robust;
	size_t robust_size;
	int *lock;                       // to be opened when it ends
	uint64_t blocked, pending;
	volatile int *cancel;
	bool interrupted;
	bool waits;
	uint64_t until;                  // it goes on at this time
	const int *futex;                // or when it is woken here
	void **variables;                // thread-local ones
	size_t variable_count;
};

static struct thread first = {.next = &first, .previous = &first, .id = 1}, *running = &first;
static struct { void *address; size_t size; } old_stack;  // of a thread that has ended

static void free_old_stack(void) {
	if (old_stack.address) corevm_free(old_stack.address, old_stack.size);
	old_stack.address = NULL;
}

// The RISC-V rt_sigaction ABI used by musl. Handlers run on the receiving
// thread, at a scheduling point or when the signal becomes unblocked.
struct action {
	void (*handler)(int);
	unsigned long flags;
	uint64_t mask;
};
static struct action actions[_NSIG];

static uint64_t bit(int sig) { return UINT64_C(1) << (sig - 1); }

static void deliver(void) {
	uint64_t ready;
	while ((ready = running->pending & ~running->blocked)) {
		int sig = __builtin_ctzll(ready) + 1;
		struct action action = actions[sig];
		running->pending &= ~bit(sig);
		if (action.handler == SIG_IGN) continue;
		if (action.handler == SIG_DFL) __builtin_trap();
		if (action.flags & SA_RESETHAND) actions[sig] = (struct action){0};
		uint64_t saved = running->blocked;
		running->blocked |= action.mask;
		if (!(action.flags & SA_NODEFER)) running->blocked |= bit(sig);
		action.handler(sig);
		running->blocked = saved;
	}
}

static long send_signal(struct thread *to, long sig) {
	if (sig < 0 || sig >= _NSIG) return -EINVAL;
	if (!sig) return 0;
	if (sig == SIGCANCEL) {
		// musl turns EINTR into deferred cancellation in __syscall_cp_c.
		if (!to->cancel || !*to->cancel) return 0;
	} else {
		if (actions[sig].handler == SIG_IGN) return 0;
		if (actions[sig].handler == SIG_DFL &&
			(sig == SIGCHLD || sig == SIGCONT || sig == SIGURG || sig == SIGWINCH)) return 0;
		to->pending |= bit(sig);
		if (to->blocked & bit(sig)) return 0;
		if (to == running) { deliver(); return 0; }
	}
	if (to->waits) to->waits = false, to->interrupted = true;
	return 0;
}

static long disposition(long sig, const struct action *set, struct action *old, long size) {
	if (sig <= 0 || sig >= _NSIG || size != sizeof(uint64_t)) return -EINVAL;
	if (set && (sig == SIGKILL || sig == SIGSTOP)) return -EINVAL;
	if (set && sig != SIGCANCEL && (set->flags & (SA_SIGINFO | SA_ONSTACK))) return -ENOSYS;
	if (old) *old = actions[sig];
	if (set) {
		actions[sig] = *set;
		if (set->handler == SIG_IGN) {
			struct thread *t = running;
			do { t->pending &= ~bit(sig); t = t->next; } while (t != running);
		}
	}
	return 0;
}

static long mask(long how, const void *set, void *old, long size) {
	if (size != sizeof(uint64_t)) return -EINVAL;
	uint64_t previous = running->blocked;
	if (set) {
		uint64_t value;
		memcpy(&value, set, sizeof value);
		switch (how) {
		case SIG_BLOCK: running->blocked |= value; break;
		case SIG_UNBLOCK: running->blocked &= ~value; break;
		case SIG_SETMASK: running->blocked = value; break;
		default: return -EINVAL;
		}
		running->blocked &= ~(bit(SIGKILL) | bit(SIGSTOP));
	}
	if (old) memcpy(old, &previous, sizeof previous);
	if (running->pending) deliver();
	return 0;
}

// Runs the other threads until this one can go on
static void give_way(void) {
	struct thread *from = running, *next;
	for (;;) {
		uint64_t now = jam_clock_now(), soonest = NEVER;
		next = from->next;
		do {
			if (next->waits && next->until <= now) next->waits = false;
			if (!next->waits) goto found;
			if (next->until < soonest) soonest = next->until;
			next = next->next;
		} while (next != from->next);
		if (soonest == NEVER) {
			static const char message[] = "every thread waits for another one\n";
			corevm_yield_console_data(COREVM_STDERR, message, sizeof message - 1);
			__builtin_trap();
		}
		jam_clock_move(soonest - now);
	}
found:
	if (next == from) return;
	if (!setjmp(from->context)) {
		running = next;
		longjmp(next->context, 1);
	}
	free_old_stack();
}

long jam_thread_sleep(uint64_t ns) {
	running->waits = true;
	running->until = ns >= NEVER - jam_clock_now() ? NEVER : jam_clock_now() + ns;
	give_way();
	bool interrupted = running->interrupted;
	running->interrupted = false;
	if (running->pending) deliver();
	return interrupted ? -EINTR : 0;
}

bool jam_thread_is_last(void) {
	for (struct thread *t = running->next; t != running; t = t->next)
		if (!t->waits || t->until != NEVER) return false;
	return true;
}

static long wait_at(int *futex, int value, const struct timespec *limit, bool until) {
	if (*futex != value) return -EAGAIN;
	uint64_t ns = NEVER;
	if (limit && jam_duration(limit, &ns)) return -EINVAL;
	if (until && ns != NEVER) ns = ns > jam_clock_now() ? ns - jam_clock_now() : 0;
	running->futex = futex;
	long error = jam_thread_sleep(ns);
	if (!running->futex) return 0;
	running->futex = NULL;
	return error ? error : -ETIMEDOUT;
}

static long wake(const int *futex, int count) {
	int woken = 0;
	for (struct thread *t = running->next; t != running && woken < count; t = t->next)
		if (t->futex == futex) t->waits = false, t->futex = NULL, woken++;
	return woken;
}

static void move_waiting(const int *from, const int *to, int count) {
	for (struct thread *t = running->next; t != running && count > 0; t = t->next)
		if (t->futex == from) t->futex = to, count--;
}

static _Noreturn void start(void) {
	free_old_stack();
	running->function(running->argument);
	__builtin_trap();  // it ends with a system call
}

static _Noreturn void end(void) {
	if (running->lock) *running->lock = 0, wake(running->lock, 1);
	for (size_t i = 0; i < running->variable_count; i++) free(running->variables[i]);
	free(running->variables);
	running->previous->next = running->next, running->next->previous = running->previous;
	give_way();
	__builtin_unreachable();
}

// From here on, what libc expects of the system. The thread itself is at the top of its stack.
int __clone(int (*function)(void *), void *stack, int flags, void *argument, ...) {
	static int last_id = 1;
	if (!(flags & CLONE_THREAD)) return -ENOSYS;  // a process
	struct thread *t = (struct thread *)(((uintptr_t)stack - sizeof *t) & -16);
	*t = (struct thread){.next = running, .previous = running->previous, .id = ++last_id, .blocked = running->blocked, .function = function, .argument = argument};
	t->context[0].__jb[12] = (uintptr_t)t;  // see musl's longjmp: the stack and where to go
	t->context[0].__jb[13] = (uintptr_t)start;
	va_list rest;
	va_start(rest, argument);
	*va_arg(rest, int *) = t->id;
	t->pointer = va_arg(rest, void *);
	t->lock = va_arg(rest, int *);
	va_end(rest);
	running->previous = running->previous->next = t;
	return t->id;
}

_Noreturn void __unmapself(void *stack, size_t size) {
	old_stack.address = stack, old_stack.size = size;
	end();
}

int __set_thread_area(void *pointer) {
	running->pointer = pointer;
	return 0;
}

uintptr_t __get_tp(void) {
	return (uintptr_t)running->pointer;
}

// musl's cancellation trampoline checks the flag and tail-calls us with it still in a0.
long _syscall_polkavm(volatile int *cancel, long n, long a, long b, long c, long d, long e, long f) {
	volatile int *saved = running->cancel;
	running->cancel = cancel;
	long result = jam_syscall(n, a, b, c, d, e, f);
	running->cancel = saved;
	return result;
}

bool jam_threads_syscall(long n, const long args[6], long *result) {
	*result = 0;
	switch (n) {
	case SYS_futex:
		switch (args[1] & FUTEX_OPERATION) {
		case FUTEX_WAIT:
		case FUTEX_WAIT_BITSET:
			*result = wait_at((int *)args[0], args[2], (const struct timespec *)args[3], (args[1] & FUTEX_OPERATION) == FUTEX_WAIT_BITSET);
			return true;
		case FUTEX_WAKE: *result = wake((int *)args[0], args[2]); return true;
		case FUTEX_REQUEUE:
			*result = wake((int *)args[0], args[2]);
			move_waiting((int *)args[0], (int *)args[4], args[3]);
			return true;
		default: *result = -ENOSYS; return true;
		}
	case SYS_sched_yield: give_way(); return true;
	case SYS_set_tid_address: running->lock = (int *)args[0]; *result = running->id; return true;
	case SYS_gettid: *result = running->id; return true;
	case SYS_kill:
		*result = args[0] == 1 || args[0] == 0 ? send_signal(running, args[1]) : -ESRCH;
		return true;
	case SYS_tkill: case SYS_get_robust_list: {
		if (n == SYS_tkill && args[0] <= 0) { *result = -EINVAL; return true; }
		struct thread *t = running;
		if (args[0]) {
			while (t->id != args[0] && t->next != running) t = t->next;
			if (t->id != args[0]) { *result = -ESRCH; return true; }
		}
		if (n == SYS_get_robust_list) {
			if (!args[1] || !args[2]) *result = -EFAULT;
			else *(void **)args[1] = t->robust, *(size_t *)args[2] = t->robust_size;
		} else *result = send_signal(t, args[1]);
		return true;
	}
	case SYS_rt_sigaction:
		*result = disposition(args[0], (const struct action *)args[1], (struct action *)args[2], args[3]);
		return true;
	case SYS_rt_sigpending:
		if (args[1] != sizeof(uint64_t)) *result = -EINVAL;
		else if (!args[0]) *result = -EFAULT;
		else memcpy((void *)args[0], &running->pending, sizeof running->pending);
		return true;
	case SYS_rt_sigprocmask:
		*result = mask(args[0], (const void *)args[1], (void *)args[2], args[3]);
		return true;
	case SYS_set_robust_list: running->robust = (void *)args[0]; running->robust_size = args[1]; return true;
	case SYS_mprotect: return true;
	case SYS_exit:
		if (running->next == running) return false;
		end();
	default: return false;
	}
}

// The compiler calls this for each use of a thread-local variable, and makes one of these for each.
struct variable {
	size_t size, align, number;
	const void *initial;
};

void *__emutls_get_address(struct variable *v) {
	static size_t count;
	if (!v->number) v->number = ++count;
	if (v->number > running->variable_count) {
		running->variables = realloc(running->variables, count * sizeof(void *));
		memset(running->variables + running->variable_count, 0, (count - running->variable_count) * sizeof(void *));
		running->variable_count = count;
	}
	void **value = &running->variables[v->number - 1];
	if (!*value) {
		size_t align = v->align < 16 ? 16 : v->align;
		*value = aligned_alloc(align, (v->size + align - 1) & -align);
		if (v->initial) memcpy(*value, v->initial, v->size);
		else memset(*value, 0, v->size);
	}
	return *value;
}
