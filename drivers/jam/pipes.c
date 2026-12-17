// pipe and socketpair: there is only one process, so they join its threads, and the loops that wait for events.
#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/un.h>
#include <time.h>
#include "internal.h"

#define FUTEX_WAIT 0
#define FUTEX_WAKE 1
#define ROOM 65536  // as in Linux

struct jam_pipe {
	int readers, writers;
	int waiting;  // threads inside a call, which may outlive both ends
	size_t start, size;
	uint8_t data[ROOM];  // a ring
};

// It changes whenever a pipe does. Who waits for one sleeps on this number
static int changes;

static void changed(void) {
	changes++;
	jam_syscall(SYS_futex, (long)&changes, FUTEX_WAKE, INT_MAX, 0, 0, 0);
}

long jam_pipes_wait(uint64_t ns) {
	struct timespec limit = {.tv_sec = ns / 1000000000, .tv_nsec = ns % 1000000000};
	long error = jam_syscall(SYS_futex, (long)&changes, FUTEX_WAIT, changes, ns == UINT64_MAX ? 0 : (long)&limit, 0, 0);
	return error == -EINTR ? error : 0;
}

struct jam_pipe *jam_pipe_new(void) {
	struct jam_pipe *pipe = malloc(sizeof *pipe);  // the pages of data that are not used cost nothing
	if (pipe) memset(pipe, 0, offsetof(struct jam_pipe, data)), pipe->readers = pipe->writers = 1;
	return pipe;
}

static void free_unused(struct jam_pipe *pipe) {
	if (!pipe->readers && !pipe->writers && !pipe->waiting) free(pipe);
}

void jam_pipe_close(struct jam_pipe *in, struct jam_pipe *out) {
	if (in) in->readers--, free_unused(in);
	if (out) out->writers--, free_unused(out);
	changed();
}

// What poll says about an end
int jam_pipe_events(const struct jam_pipe *in, const struct jam_pipe *out) {
	int events = 0;
	if (in && in->size) events |= POLLIN;
	if (in && !in->writers) events |= out ? POLLIN | POLLHUP : POLLHUP;
	if (out && !out->readers) events |= in ? POLLOUT : POLLERR;
	if (out && ROOM - out->size >= PIPE_BUF) events |= POLLOUT;
	return events;
}

size_t jam_pipe_size(const struct jam_pipe *in) { return in ? in->size : 0; }

static long wait_for(struct jam_pipe *pipe, bool nonblock) {
	if (nonblock) return -EAGAIN;
	pipe->waiting++;
	long error = jam_pipes_wait(UINT64_MAX);
	pipe->waiting--;
	return error;
}

long jam_pipe_read(struct jam_pipe *pipe, uint8_t *to, size_t size, bool nonblock, bool peek) {
	if (!pipe) return -EBADF;
	if (!size) return 0;
	while (!pipe->size) {
		if (!pipe->writers) return 0;
		long error = wait_for(pipe, nonblock);
		if (!pipe->readers) { free_unused(pipe); return -EBADF; }
		if (error) return error;
	}
	if (size > pipe->size) size = pipe->size;
	size_t first = ROOM - pipe->start < size ? ROOM - pipe->start : size;
	memcpy(to, pipe->data + pipe->start, first);
	memcpy(to + first, pipe->data, size - first);
	if (peek) return size;
	pipe->start = (pipe->start + size) % ROOM, pipe->size -= size;
	if (!pipe->size) pipe->start = 0;  // so that few pages are used
	changed();
	return size;
}

// Without a reader there is an error but no SIGPIPE
long jam_pipe_write(struct jam_pipe *pipe, const uint8_t *from, size_t size, bool nonblock) {
	if (!pipe) return -EBADF;
	size_t done = 0;
	while (done < size) {
		if (!pipe->writers) { free_unused(pipe); return done ? (long)done : -EBADF; }
		if (!pipe->readers) return done ? (long)done : -EPIPE;
		size_t part = size - done, room = ROOM - pipe->size;
		// Up to PIPE_BUF bytes go together or not at all
		if (!room || (size <= PIPE_BUF && room < size)) {
			long error = wait_for(pipe, nonblock);
			if (error) return done ? (long)done : error;
			continue;
		}
		if (part > room) part = room;
		size_t end = (pipe->start + pipe->size) % ROOM, first = ROOM - end < part ? ROOM - end : part;
		memcpy(pipe->data + end, from + done, first);
		memcpy(pipe->data, from + done + first, part - first);
		pipe->size += part, done += part;
		changed();
	}
	return done;
}

static long name(struct sockaddr *address, socklen_t *size) {
	if (!address || !size) return -EFAULT;
	sa_family_t family = AF_UNIX;
	memcpy(address, &family, *size < sizeof family ? *size : sizeof family);
	*size = sizeof family;
	return 0;
}

static long option(int level, int option, int *value, socklen_t *size) {
	if (level != SOL_SOCKET) return -ENOPROTOOPT;
	if (!value || !size) return -EFAULT;
	if (*size < sizeof *value) return -EINVAL;
	switch (option) {
	case SO_TYPE: *value = SOCK_STREAM; break;
	case SO_DOMAIN: *value = AF_UNIX; break;
	case SO_SNDBUF: case SO_RCVBUF: *value = ROOM; break;
	default: *value = 0;
	}
	*size = sizeof *value;
	return 0;
}

// The calls that only a socket has. There is no network: both ends are here.
bool jam_pipes_syscall(long n, const long args[6], long *result) {
	struct jam_pipe *in, *out;
	int flags;
	switch (n) {
	case SYS_pipe2: *result = jam_pipe_open((int *)args[0], args[1], false); return true;
	case SYS_socketpair:
		if (args[0] != AF_UNIX) *result = -EAFNOSUPPORT;
		else if ((args[1] & ~(SOCK_NONBLOCK | SOCK_CLOEXEC)) != SOCK_STREAM) *result = -EPROTONOSUPPORT;
		else *result = jam_pipe_open((int *)args[3], (args[1] & SOCK_NONBLOCK ? O_NONBLOCK : 0) | (args[1] & SOCK_CLOEXEC ? O_CLOEXEC : 0), true);
		return true;
	case SYS_sendto: case SYS_recvfrom: case SYS_sendmsg: case SYS_recvmsg: case SYS_shutdown:
	case SYS_getsockname: case SYS_getpeername: case SYS_getsockopt: case SYS_setsockopt: break;
	default: return false;
	}
	if (!jam_pipe_ends(args[0], &in, &out, &flags)) { *result = -EBADF; return true; }
	if (!in || !out) { *result = -ENOTSOCK; return true; }
	switch (n) {
	case SYS_sendto:
		*result = args[4] ? -EISCONN : jam_pipe_write(out, (const uint8_t *)args[1], args[2], flags & O_NONBLOCK || args[3] & MSG_DONTWAIT);
		return true;
	case SYS_recvfrom:
		if (args[3] & ~(MSG_DONTWAIT | MSG_PEEK | MSG_NOSIGNAL)) *result = -EOPNOTSUPP;
		else *result = jam_pipe_read(in, (uint8_t *)args[1], args[2], flags & O_NONBLOCK || args[3] & MSG_DONTWAIT, args[3] & MSG_PEEK);
		if (*result >= 0 && args[4] && args[5]) name((struct sockaddr *)args[4], (socklen_t *)args[5]);
		return true;
	case SYS_getsockname: case SYS_getpeername: *result = name((struct sockaddr *)args[1], (socklen_t *)args[2]); return true;
	case SYS_getsockopt: *result = option(args[1], args[2], (int *)args[3], (socklen_t *)args[4]); return true;
	case SYS_setsockopt: *result = args[1] == SOL_SOCKET ? 0 : -ENOPROTOOPT; return true;
	default: *result = -EOPNOTSUPP; return true;
	}
}
