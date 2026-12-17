// Standard input: the messages typed in the monitor, each of them a line. A program that waits for one
// is suspended and costs nothing until it comes. The message ^D ends the input.
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <termios.h>
#include "corevm_guest.h"
#include "internal.h"
#include "jam.h"

#define SECOND 1000000000ull

static char *line;
static size_t room, start, end;
static bool ended;
static int flags[3];

static struct termios terminal = {
	.c_cc = {[VINTR] = 3, [VEOF] = 4, [VMIN] = 1, [VERASE] = 127, [VKILL] = 21},
	.c_iflag = ICRNL, .c_oflag = OPOST | ONLCR, .c_cflag = CS8 | CREAD, .c_lflag = ICANON | ECHO | ISIG,
};

static int has_input(bool wait) {
	while (start == end && !ended) {
		if (!line) {
			line = malloc(1024);
			if (!line) return -ENOMEM;
			room = 1024;
		}
		bool sleep = wait && jam_thread_is_last();
		size_t size = sleep ? corevm_read_console_data_into(line, room - 1) : corevm_try_read_console_data_into(line, room - 1);
		if (size == (size_t)COREVM_NONE) {
			if (!wait) return false;
			if (jam_sleep(SECOND / 60)) return -EINTR;
			continue;
		}
		if (size > room - 1) {
			if (room > UINT32_MAX / 2) return -ENOMEM;
			char *larger = realloc(line, room * 2);
			if (!larger) return -ENOMEM;
			line = larger, room *= 2;
			continue;
		}
		if (size == 2 && !memcmp(line, "^D", 2)) return ended = true;
		start = 0, end = size;
		if (terminal.c_lflag & ICANON && (!size || line[size - 1] != '\n')) line[end++] = '\n';
		const char *echo = getenv("JAM_ECHO");
		if (terminal.c_lflag & ECHO && (!echo || *echo != '0')) corevm_yield_console_data(COREVM_STDOUT, line, end);
	}
	return true;
}

static long read_input(void *buffer, size_t size) {
	if (!size) return 0;
	bool nonblock = flags[0] & O_NONBLOCK;
	bool immediate = !(terminal.c_lflag & ICANON) && !terminal.c_cc[VMIN];
	int available = has_input(!immediate && !nonblock);
	if (available < 0) return available;
	if (!available) {
		if (nonblock) return -EAGAIN;
		if (terminal.c_cc[VTIME] && jam_sleep(terminal.c_cc[VTIME] * (SECOND / 10))) return -EINTR;
		available = has_input(false);
		if (available <= 0) return available;
	}
	if (start == end) return 0;
	if (size > end - start) size = end - start;
	memcpy(buffer, line + start, size);
	start += size;
	return size;
}

static long read_parts(const struct iovec *parts, int count) {
	long total = 0;
	for (int i = 0; i < count && (!total || start < end); i++) {
		long n = read_input(parts[i].iov_base, parts[i].iov_len);
		if (n < 0) return total ? total : n;
		total += n;
	}
	return total;
}

// The host ends the program if a part is empty and has no address, which is how musl flushes a file.
// And a call costs 40000 gas however little it writes, so short parts go together.
static long write_parts(long fd, const struct iovec *parts, int count) {
	uint8_t together[1024];
	size_t size = 0, total = 0;
	for (int i = 0; i < count; i++) {
		if (!parts[i].iov_len) continue;
		if (parts[i].iov_len > sizeof together - size) {
			if (size) host_syscall(SYS_write, fd, (long)together, size, 0, 0, 0);
			size = 0;
		}
		if (parts[i].iov_len > sizeof together) {
			host_syscall(SYS_write, fd, (long)parts[i].iov_base, parts[i].iov_len, 0, 0, 0);
		} else {
			memcpy(together + size, parts[i].iov_base, parts[i].iov_len);
			size += parts[i].iov_len;
		}
		total += parts[i].iov_len;
	}
	if (size) host_syscall(SYS_write, fd, (long)together, size, 0, 0, 0);
	return total;
}

// Waits for input at most this long. With no limit, until it comes.
static long wait_input(uint64_t ns) {
	if (ns == UINT64_MAX) return has_input(true);
	int available = has_input(false);
	if (available || !ns) return available;
	if (jam_sleep(ns)) return -EINTR;
	return has_input(false);
}

// What poll says about a file that is open, if it is not the console. The others never make a program wait
static int events(long fd) {
	struct jam_pipe *in, *out;
	int flags;
	return jam_pipe_ends(fd, &in, &out, &flags) && (in || out) ? jam_pipe_events(in, out) : POLLIN | POLLOUT;
}

static bool is_pipe(long fd) {
	struct jam_pipe *in, *out;
	int flags;
	return jam_pipe_ends(fd, &in, &out, &flags) && (in || out);
}

static long look(struct pollfd *files, size_t count) {
	long ready = 0;
	for (size_t i = 0; i < count; i++) {
		files[i].revents = 0;
		if (files[i].fd < 0) continue;
		if (!files[i].fd && files[i].events & POLLIN) {
			int available = has_input(false);
			if (available < 0) return available;
			files[i].revents = available ? POLLIN : 0;
		}
		if (files[i].fd <= 2) files[i].revents |= files[i].events & (files[i].fd ? POLLIN | POLLOUT : POLLOUT);
		else if (!jam_file_open(files[i].fd)) files[i].revents = POLLNVAL;
		else files[i].revents = events(files[i].fd) & (files[i].events | POLLHUP | POLLERR);
		ready += files[i].revents != 0;
	}
	return ready;
}

// Only the console and the pipes make a program wait
static long wait_files(struct pollfd *files, size_t count, uint64_t ns) {
	bool console = false, pipes = false;
	for (size_t i = 0; i < count; i++) {
		if (!files[i].fd && files[i].events & POLLIN) console = true;
		else if (is_pipe(files[i].fd)) pipes = true;
	}
	for (;;) {
		long ready = look(files, count);
		if (ready || !ns) return ready;
		if (!pipes) {
			long input = console ? wait_input(ns) : jam_sleep(ns);
			if (input < 0) return input;
			return look(files, count);
		}
		// A message may come while the other threads work, and nobody says so
		if (console && ns == UINT64_MAX && jam_thread_is_last()) {
			int input = has_input(true);
			if (input < 0) return input;
			continue;
		}
		uint64_t start = jam_clock_now(), part = console && !jam_thread_is_last() && ns > SECOND / 60 ? SECOND / 60 : ns;
		long error = jam_pipes_wait(part);
		if (error) return error;
		uint64_t passed = jam_clock_now() - start;
		if (ns != UINT64_MAX) ns = passed < ns ? ns - passed : 0;
	}
}

static long poll_files(struct pollfd *files, size_t count, const struct timespec *limit) {
	uint64_t ns = UINT64_MAX;
	if (limit && jam_duration(limit, &ns)) return -EINVAL;
	return wait_files(files, count, ns);
}

static long select_files(int count, fd_set *in, fd_set *out, fd_set *except, const struct timespec *limit) {
	uint64_t ns = UINT64_MAX;
	if (limit && jam_duration(limit, &ns)) return -EINVAL;
	if (count < 0 || count > FD_SETSIZE) return -EINVAL;
	size_t used = 0;
	struct pollfd *files = malloc((count ? count : 1) * sizeof *files);
	if (!files) return -ENOMEM;
	for (int i = 0; i < count; i++) {
		int wanted = (in && FD_ISSET(i, in) ? POLLIN : 0) | (out && FD_ISSET(i, out) ? POLLOUT : 0);
		if (!wanted && !(except && FD_ISSET(i, except))) continue;
		if (i > 2 && !jam_file_open(i)) { free(files); return -EBADF; }
		files[used++] = (struct pollfd){.fd = i, .events = wanted};
	}
	long ready = wait_files(files, used, ns);
	if (ready >= 0) {
		ready = 0;
		if (in) FD_ZERO(in);
		if (out) FD_ZERO(out);
		if (except) FD_ZERO(except);
		for (size_t i = 0; i < used; i++) {
			// An end without the other one can be read, and says so, or written, and fails
			if (files[i].events & POLLIN && files[i].revents & (POLLIN | POLLHUP)) FD_SET(files[i].fd, in), ready++;
			if (files[i].events & POLLOUT && files[i].revents & (POLLOUT | POLLERR)) FD_SET(files[i].fd, out), ready++;
		}
	}
	free(files);
	return ready;
}

static long describe(struct stat *st) {
	*st = (struct stat){.st_mode = S_IFCHR | 0620, .st_nlink = 1, .st_blksize = 1024};
	return 0;
}

static long control(long request, void *value) {
	switch (request) {
	case TIOCGWINSZ: *(struct winsize *)value = (struct winsize){ .ws_row = 25, .ws_col = 80 }; return 0;
	case FIONREAD: has_input(false); *(int *)value = end - start; return 0;
	case TCGETS: memcpy(value, &terminal, sizeof terminal); return 0;
	case TCSETS: case TCSETSW: case TCSETSF: memcpy(&terminal, value, sizeof terminal); return 0;
	default: return -ENOTTY;
	}
}

bool jam_console_syscall(long n, const long args[6], long *result) {
	long fd = args[0];
	if (n == SYS_ppoll) {
		*result = poll_files((struct pollfd *)args[0], args[1], (const struct timespec *)args[2]);
		return true;
	}
	if (n == SYS_pselect6) {
		*result = select_files(args[0], (fd_set *)args[1], (fd_set *)args[2], (fd_set *)args[3], (const struct timespec *)args[4]);
		return true;
	}
	if (fd < 0 || fd > 2) return false;
	switch (n) {
	case SYS_read: *result = read_input((void *)args[1], args[2]); return true;
	case SYS_readv: *result = read_parts((const struct iovec *)args[1], args[2]); return true;
	case SYS_write: *result = !args[2] ? 0 : host_syscall(n, fd, args[1], args[2], 0, 0, 0); return true;
	case SYS_writev: *result = write_parts(fd, (const struct iovec *)args[1], args[2]); return true;
	case SYS_ioctl: *result = control(args[1], (void *)args[2]); return true;
	case SYS_fstat: *result = describe((struct stat *)args[1]); return true;
	case SYS_lseek: *result = -ESPIPE; return true;
	case SYS_fcntl:
		switch (args[1]) {
		case F_GETFL: *result = O_RDWR | flags[fd]; break;
		case F_SETFL: flags[fd] = args[2] & O_NONBLOCK; *result = 0; break;
		case F_GETFD: case F_SETFD: *result = 0; break;
		case F_DUPFD: case F_DUPFD_CLOEXEC: *result = -ENOSYS; break;
		default: *result = -EINVAL;
		}
		return true;
	case SYS_close: case SYS_fsync: *result = 0; return true;
	default: return false;
	}
}
