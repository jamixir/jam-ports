// WASI (preview 1) on the C library of the kit: what a program for wasm32-wasi asks of its system.
// Its files are the program's disk, opened to it as the directory "/" (file descriptor 3).
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "wasi.h"

typedef struct w2c_wasi__snapshot__preview1 Wasi;

enum {
	OK = 0, ACCES = 2, BADF = 8, EXIST = 20, INVAL = 28, IO = 29, ISDIR = 31, NAMETOOLONG = 37,
	NOENT = 44, NOSPC = 51, NOSYS = 52, NOTDIR = 54, NOTEMPTY = 55, PERM = 63,
};

enum { CHARACTER_DEVICE = 2, DIRECTORY = 3, REGULAR_FILE = 4, SYMBOLIC_LINK = 7 };

// The name by which the program knows its directory
#define ROOT "/"

int wasi_open_root(void) {
	int fd = open(ROOT, O_RDONLY | O_DIRECTORY);
	if (fd < 0 || fd == WASI_ROOT) return fd;
	int moved = dup2(fd, WASI_ROOT);
	close(fd);
	return moved;
}

static uint32_t error(void) {
	switch (errno) {
	case EACCES: return ACCES;
	case EBADF: return BADF;
	case EEXIST: return EXIST;
	case EISDIR: return ISDIR;
	case ENAMETOOLONG: return NAMETOOLONG;
	case ENOENT: return NOENT;
	case ENOSPC: return NOSPC;
	case ENOSYS: return NOSYS;
	case ENOTDIR: return NOTDIR;
	case ENOTEMPTY: return NOTEMPTY;
	case EPERM: return PERM;
	case EINVAL: return INVAL;
	default: return IO;
	}
}

// Where an address of the program is here, if all of its size is in its memory
static uint8_t *at(Wasi *wasi, uint32_t address, uint64_t size) {
	if ((uint64_t)address + size > wasi->memory->size) wasm_rt_trap(WASM_RT_TRAP_OOB);
	return wasi->memory->data + address;
}

static void put8(Wasi *wasi, uint32_t address, uint8_t value) { *at(wasi, address, 1) = value; }
static void put32(Wasi *wasi, uint32_t address, uint32_t value) { memcpy(at(wasi, address, 4), &value, 4); }
static void put64(Wasi *wasi, uint32_t address, uint64_t value) { memcpy(at(wasi, address, 8), &value, 8); }

static uint16_t get16(Wasi *wasi, uint32_t address) {
	uint16_t value;
	memcpy(&value, at(wasi, address, 2), 2);
	return value;
}

static uint32_t get32(Wasi *wasi, uint32_t address) {
	uint32_t value;
	memcpy(&value, at(wasi, address, 4), 4);
	return value;
}

static uint64_t get64(Wasi *wasi, uint32_t address) {
	uint64_t value;
	memcpy(&value, at(wasi, address, 8), 8);
	return value;
}

static uint64_t nanoseconds(struct timespec time) { return (uint64_t)time.tv_sec * 1000000000u + time.tv_nsec; }

// Arguments and the environment: the count and size, then the pointers and the bytes
static uint32_t strings_sizes(Wasi *wasi, char **list, int count, uint32_t count_at, uint32_t size_at) {
	uint32_t size = 0;
	for (int i = 0; i < count; i++) size += strlen(list[i]) + 1;
	put32(wasi, count_at, count);
	put32(wasi, size_at, size);
	return OK;
}

static uint32_t strings_get(Wasi *wasi, char **list, int count, uint32_t pointers, uint32_t buffer) {
	for (int i = 0; i < count; i++) {
		size_t length = strlen(list[i]) + 1;
		memcpy(at(wasi, buffer, length), list[i], length);
		put32(wasi, pointers + 4 * i, buffer);
		buffer += length;
	}
	return OK;
}

extern char **environ;

static int environ_count(void) {
	int count = 0;
	while (environ && environ[count]) count++;
	return count;
}

uint32_t w2c_wasi__snapshot__preview1_args_sizes_get(Wasi *wasi, uint32_t count, uint32_t size) {
	return strings_sizes(wasi, wasi->argv, wasi->argc, count, size);
}

uint32_t w2c_wasi__snapshot__preview1_args_get(Wasi *wasi, uint32_t pointers, uint32_t buffer) {
	return strings_get(wasi, wasi->argv, wasi->argc, pointers, buffer);
}

uint32_t w2c_wasi__snapshot__preview1_environ_sizes_get(Wasi *wasi, uint32_t count, uint32_t size) {
	return strings_sizes(wasi, environ, environ_count(), count, size);
}

uint32_t w2c_wasi__snapshot__preview1_environ_get(Wasi *wasi, uint32_t pointers, uint32_t buffer) {
	return strings_get(wasi, environ, environ_count(), pointers, buffer);
}

uint32_t w2c_wasi__snapshot__preview1_clock_res_get(Wasi *wasi, uint32_t clock, uint32_t result) {
	(void)clock;
	put64(wasi, result, 1000);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_clock_time_get(Wasi *wasi, uint32_t clock, uint64_t precision, uint32_t result) {
	struct timespec now;
	(void)precision;
	if (clock_gettime(clock == 0 ? CLOCK_REALTIME : CLOCK_MONOTONIC, &now) != 0) return INVAL;
	put64(wasi, result, nanoseconds(now));
	return OK;
}

// The same numbers in every run, as everything on JAM
uint32_t w2c_wasi__snapshot__preview1_random_get(Wasi *wasi, uint32_t buffer, uint32_t length) {
	static uint64_t state = 0x9E3779B97F4A7C15ull;
	uint8_t *bytes = at(wasi, buffer, length);
	for (uint32_t i = 0; i < length; i++) {
		state ^= state << 13, state ^= state >> 7, state ^= state << 17;
		bytes[i] = (uint8_t)state;
	}
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_sched_yield(Wasi *wasi) {
	(void)wasi;
	sched_yield();
	return OK;
}

void w2c_wasi__snapshot__preview1_proc_exit(Wasi *wasi, uint32_t code) {
	(void)wasi;
	exit((int)code);
}

uint32_t w2c_wasi__snapshot__preview1_proc_raise(Wasi *wasi, uint32_t signal) {
	(void)wasi, (void)signal;
	return NOSYS;
}

// Reads and writes: lists of (address, length) in the program's memory

uint32_t w2c_wasi__snapshot__preview1_fd_write(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint32_t written) {
	uint32_t total = 0;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t buffer = get32(wasi, vectors + 8 * i), length = get32(wasi, vectors + 8 * i + 4);
		for (uint32_t done = 0; done < length;) {
			ssize_t n = write(fd, at(wasi, buffer + done, length - done), length - done);
			if (n < 0) return error();
			done += n;
		}
		total += length;
	}
	put32(wasi, written, total);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_read(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint32_t read_at) {
	uint32_t total = 0;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t buffer = get32(wasi, vectors + 8 * i), length = get32(wasi, vectors + 8 * i + 4);
		ssize_t n = read(fd, at(wasi, buffer, length), length);
		if (n < 0) return error();
		total += n;
		if ((uint32_t)n < length) break;
	}
	put32(wasi, read_at, total);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_pread(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint64_t offset, uint32_t read_at) {
	uint32_t total = 0;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t buffer = get32(wasi, vectors + 8 * i), length = get32(wasi, vectors + 8 * i + 4);
		ssize_t n = pread(fd, at(wasi, buffer, length), length, (off_t)(offset + total));
		if (n < 0) return error();
		total += n;
		if ((uint32_t)n < length) break;
	}
	put32(wasi, read_at, total);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_seek(Wasi *wasi, uint32_t fd, uint64_t offset, uint32_t whence, uint32_t result) {
	off_t position = lseek(fd, (off_t)offset, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
	if (position < 0) return error();
	put64(wasi, result, (uint64_t)position);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_tell(Wasi *wasi, uint32_t fd, uint32_t result) {
	return w2c_wasi__snapshot__preview1_fd_seek(wasi, fd, 0, 1, result);
}

uint32_t w2c_wasi__snapshot__preview1_fd_close(Wasi *wasi, uint32_t fd) {
	(void)wasi;
	return close(fd) == 0 ? OK : error();
}

uint32_t w2c_wasi__snapshot__preview1_fd_sync(Wasi *wasi, uint32_t fd) {
	(void)wasi, (void)fd;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_datasync(Wasi *wasi, uint32_t fd) {
	(void)wasi, (void)fd;
	return OK;
}

// Descriptions of files

static uint8_t file_type(mode_t mode) {
	if (S_ISDIR(mode)) return DIRECTORY;
	if (S_ISREG(mode)) return REGULAR_FILE;
	if (S_ISLNK(mode)) return SYMBOLIC_LINK;
	if (S_ISCHR(mode)) return CHARACTER_DEVICE;
	return 0;
}

// The filestat of WASI: device, inode, type, links, size and three times
static void put_filestat(Wasi *wasi, uint32_t address, const struct stat *stat) {
	memset(at(wasi, address, 64), 0, 64);
	put64(wasi, address, stat->st_dev);
	put64(wasi, address + 8, stat->st_ino);
	put8(wasi, address + 16, file_type(stat->st_mode));
	put64(wasi, address + 24, stat->st_nlink);
	put64(wasi, address + 32, stat->st_size);
	put64(wasi, address + 40, nanoseconds(stat->st_atim));
	put64(wasi, address + 48, nanoseconds(stat->st_mtim));
	put64(wasi, address + 56, nanoseconds(stat->st_ctim));
}

uint32_t w2c_wasi__snapshot__preview1_fd_fdstat_get(Wasi *wasi, uint32_t fd, uint32_t result) {
	struct stat stat;
	uint8_t type = CHARACTER_DEVICE;
	if (fd > 2) {
		if (fstat(fd, &stat) != 0) return error();
		type = file_type(stat.st_mode);
	}
	memset(at(wasi, result, 24), 0, 24);
	put8(wasi, result, type);
	put64(wasi, result + 8, ~0ull);
	put64(wasi, result + 16, ~0ull);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_fdstat_set_flags(Wasi *wasi, uint32_t fd, uint32_t flags) {
	(void)wasi, (void)fd, (void)flags;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_filestat_get(Wasi *wasi, uint32_t fd, uint32_t result) {
	struct stat stat;
	if (fstat(fd, &stat) != 0) return error();
	put_filestat(wasi, result, &stat);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_filestat_set_size(Wasi *wasi, uint32_t fd, uint64_t size) {
	(void)wasi;
	return ftruncate(fd, (off_t)size) == 0 ? OK : error();
}

// The directory "/" is the only one that the program starts with

uint32_t w2c_wasi__snapshot__preview1_fd_prestat_get(Wasi *wasi, uint32_t fd, uint32_t result) {
	if (wasi->root < 0 || fd != (uint32_t)wasi->root) return BADF;
	put32(wasi, result, 0);
	put32(wasi, result + 4, strlen(ROOT));
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_prestat_dir_name(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length) {
	if (wasi->root < 0 || fd != (uint32_t)wasi->root || length < strlen(ROOT)) return BADF;
	memcpy(at(wasi, path, strlen(ROOT)), ROOT, strlen(ROOT));
	return OK;
}

// A path of the program, relative to one of its directories, as a path here
static uint32_t local_path(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length, char *out, size_t size) {
	if (wasi->root < 0 || fd != (uint32_t)wasi->root) return BADF;
	if (length + 2 > size) return NAMETOOLONG;
	out[0] = '/';
	memcpy(out + 1, at(wasi, path, length), length);
	out[length + 1] = 0;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_path_open(Wasi *wasi, uint32_t fd, uint32_t lookup, uint32_t path, uint32_t length,
		uint32_t open, uint64_t rights, uint64_t inherited, uint32_t fd_flags, uint32_t result) {
	char name[4096];
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	(void)lookup, (void)inherited;
	if (status != OK) return status;
	// Rights: bit 1 reads, bit 6 writes. Open: 1 creates, 2 a directory, 4 only a new one, 8 empties it
	int writes = (rights & (1ull << 6)) != 0, reads = (rights & (1ull << 1)) != 0;
	int flags = writes ? (reads ? O_RDWR : O_WRONLY) : O_RDONLY;
	if (open & 1) flags |= O_CREAT;
	if (open & 2) flags = O_RDONLY | O_DIRECTORY;
	if (open & 4) flags |= O_EXCL;
	if (open & 8) flags |= O_TRUNC;
	if (fd_flags & 1) flags |= O_APPEND;
	int opened = openat(AT_FDCWD, name, flags, 0644);
	if (opened < 0) return error();
	put32(wasi, result, opened);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_path_filestat_get(Wasi *wasi, uint32_t fd, uint32_t lookup, uint32_t path, uint32_t length, uint32_t result) {
	char name[4096];
	struct stat info;
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	if (status != OK) return status;
	if (((lookup & 1) ? stat(name, &info) : lstat(name, &info)) != 0) return error();
	put_filestat(wasi, result, &info);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_path_create_directory(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length) {
	char name[4096];
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	if (status != OK) return status;
	return mkdir(name, 0755) == 0 ? OK : error();
}

uint32_t w2c_wasi__snapshot__preview1_path_remove_directory(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length) {
	char name[4096];
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	if (status != OK) return status;
	return rmdir(name) == 0 ? OK : error();
}

uint32_t w2c_wasi__snapshot__preview1_path_unlink_file(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length) {
	char name[4096];
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	if (status != OK) return status;
	return unlink(name) == 0 ? OK : error();
}

uint32_t w2c_wasi__snapshot__preview1_path_rename(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length, uint32_t to_fd,
		uint32_t to_path, uint32_t to_length) {
	char from[4096], to[4096];
	uint32_t status = local_path(wasi, fd, path, length, from, sizeof from);
	if (status == OK) status = local_path(wasi, to_fd, to_path, to_length, to, sizeof to);
	if (status != OK) return status;
	return rename(from, to) == 0 ? OK : error();
}

// The entries of a directory from a cookie on, each one a dirent of WASI (next cookie, inode, name length, type) and its name.
// The buffer ends where the entries end, or where it is full, also in the middle of one.
uint32_t w2c_wasi__snapshot__preview1_fd_readdir(Wasi *wasi, uint32_t fd, uint32_t buffer, uint32_t size, uint64_t cookie, uint32_t used) {
	int copy = dup(fd);
	DIR *dir = copy < 0 ? NULL : fdopendir(copy);
	if (!dir) {
		if (copy >= 0) close(copy);
		return error();
	}
	uint32_t written = 0;
	uint64_t index = 0;
	struct dirent *entry;
	while ((entry = readdir(dir)) && written < size) {
		if (index++ < cookie) continue;
		uint8_t record[24];
		uint32_t name_length = strlen(entry->d_name);
		uint64_t next = index;
		memcpy(record, &next, 8);
		uint64_t inode = entry->d_ino;
		memcpy(record + 8, &inode, 8);
		memcpy(record + 16, &name_length, 4);
		record[20] = entry->d_type == DT_DIR ? DIRECTORY : entry->d_type == DT_REG ? REGULAR_FILE : entry->d_type == DT_LNK ? SYMBOLIC_LINK : 0;
		record[21] = record[22] = record[23] = 0;
		for (uint32_t i = 0; i < 24 && written < size; i++) put8(wasi, buffer + written++, record[i]);
		for (uint32_t i = 0; i < name_length && written < size; i++) put8(wasi, buffer + written++, (uint8_t)entry->d_name[i]);
	}
	closedir(dir);
	put32(wasi, used, written);
	return OK;
}

// Waits for the earliest of its clocks. Files and the terminal are always ready.
uint32_t w2c_wasi__snapshot__preview1_poll_oneoff(Wasi *wasi, uint32_t in, uint32_t out, uint32_t count, uint32_t events) {
	struct timespec spec;
	clock_gettime(CLOCK_MONOTONIC, &spec);
	uint64_t now = nanoseconds(spec), wait = UINT64_MAX;
	// A subscription: user data, then its kind (0 a clock) and for a clock its id, timeout, precision and flags
	for (uint32_t i = 0; i < count; i++) {
		uint32_t subscription = in + 48 * i;
		uint64_t relative = 0;
		if (*at(wasi, subscription + 8, 1) == 0) {
			uint64_t timeout = get64(wasi, subscription + 24);
			relative = (get16(wasi, subscription + 40) & 1) ? (timeout > now ? timeout - now : 0) : timeout;
		}
		if (relative < wait) wait = relative;
	}
	if (wait > 0 && wait != UINT64_MAX) {
		struct timespec sleep = {(time_t)(wait / 1000000000u), (long)(wait % 1000000000u)};
		nanosleep(&sleep, NULL);
	}
	// An event for each subscription that is due: its user data, no error, its kind
	uint32_t ready = 0;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t subscription = in + 48 * i, event = out + 32 * ready;
		if (*at(wasi, subscription + 8, 1) == 0) {
			uint64_t timeout = get64(wasi, subscription + 24);
			uint64_t relative = (get16(wasi, subscription + 40) & 1) ? (timeout > now ? timeout - now : 0) : timeout;
			if (relative > wait) continue;
		}
		memset(at(wasi, event, 32), 0, 32);
		put64(wasi, event, get64(wasi, subscription));
		put8(wasi, event + 10, *at(wasi, subscription + 8, 1));
		ready++;
	}
	put32(wasi, events, ready);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_pwrite(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint64_t offset, uint32_t written) {
	uint32_t total = 0;
	for (uint32_t i = 0; i < count; i++) {
		uint32_t buffer = get32(wasi, vectors + 8 * i), length = get32(wasi, vectors + 8 * i + 4);
		ssize_t n = pwrite(fd, at(wasi, buffer, length), length, (off_t)(offset + total));
		if (n < 0) return error();
		total += n;
		if ((uint32_t)n < length) break;
	}
	put32(wasi, written, total);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_renumber(Wasi *wasi, uint32_t from, uint32_t to) {
	(void)wasi;
	if (dup2(from, to) < 0) return error();
	close(from);
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_path_readlink(Wasi *wasi, uint32_t fd, uint32_t path, uint32_t length, uint32_t buffer,
		uint32_t size, uint32_t used) {
	char name[4096];
	uint32_t status = local_path(wasi, fd, path, length, name, sizeof name);
	if (status != OK) return status;
	ssize_t n = readlink(name, (char *)at(wasi, buffer, size), size);
	if (n < 0) return error();
	put32(wasi, used, (uint32_t)n);
	return OK;
}

// Advice, rights and times change nothing here
uint32_t w2c_wasi__snapshot__preview1_fd_advise(Wasi *wasi, uint32_t fd, uint64_t offset, uint64_t length, uint32_t advice) {
	(void)wasi, (void)fd, (void)offset, (void)length, (void)advice;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_fdstat_set_rights(Wasi *wasi, uint32_t fd, uint64_t base, uint64_t inherited) {
	(void)wasi, (void)fd, (void)base, (void)inherited;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_fd_filestat_set_times(Wasi *wasi, uint32_t fd, uint64_t accessed, uint64_t modified, uint32_t flags) {
	(void)wasi, (void)fd, (void)accessed, (void)modified, (void)flags;
	return OK;
}

uint32_t w2c_wasi__snapshot__preview1_path_filestat_set_times(Wasi *wasi, uint32_t fd, uint32_t lookup, uint32_t path, uint32_t length,
		uint64_t accessed, uint64_t modified, uint32_t flags) {
	(void)wasi, (void)fd, (void)lookup, (void)path, (void)length, (void)accessed, (void)modified, (void)flags;
	return OK;
}

// What the files of the kit do not have
uint32_t w2c_wasi__snapshot__preview1_fd_allocate(Wasi *wasi, uint32_t fd, uint64_t offset, uint64_t length) {
	(void)wasi, (void)fd, (void)offset, (void)length;
	return NOSYS;
}

uint32_t w2c_wasi__snapshot__preview1_path_link(Wasi *wasi, uint32_t fd, uint32_t lookup, uint32_t path, uint32_t length, uint32_t to_fd,
		uint32_t to_path, uint32_t to_length) {
	(void)wasi, (void)fd, (void)lookup, (void)path, (void)length, (void)to_fd, (void)to_path, (void)to_length;
	return NOSYS;
}

uint32_t w2c_wasi__snapshot__preview1_path_symlink(Wasi *wasi, uint32_t target, uint32_t target_length, uint32_t fd, uint32_t path,
		uint32_t length) {
	(void)wasi, (void)target, (void)target_length, (void)fd, (void)path, (void)length;
	return NOSYS;
}

// The network: never on JAM, where every validator has to repeat the run
uint32_t w2c_wasi__snapshot__preview1_sock_accept(Wasi *wasi, uint32_t fd, uint32_t flags, uint32_t result) {
	(void)wasi, (void)fd, (void)flags, (void)result;
	return NOSYS;
}

uint32_t w2c_wasi__snapshot__preview1_sock_recv(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint32_t flags, uint32_t length,
		uint32_t out_flags) {
	(void)wasi, (void)fd, (void)vectors, (void)count, (void)flags, (void)length, (void)out_flags;
	return NOSYS;
}

uint32_t w2c_wasi__snapshot__preview1_sock_send(Wasi *wasi, uint32_t fd, uint32_t vectors, uint32_t count, uint32_t flags, uint32_t length) {
	(void)wasi, (void)fd, (void)vectors, (void)count, (void)flags, (void)length;
	return NOSYS;
}

uint32_t w2c_wasi__snapshot__preview1_sock_shutdown(Wasi *wasi, uint32_t fd, uint32_t how) {
	(void)wasi, (void)fd, (void)how;
	return NOSYS;
}
