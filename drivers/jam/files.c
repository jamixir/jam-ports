// CoreVM's files are read-only. What the program writes stays here, in its own memory, on top of them,
// and CoreVM keeps that memory from one work package to the next.
#define _GNU_SOURCE
#include "internal.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <unistd.h>

#define FIRST_FD 3  // after the console
#define CHUNK 65536

enum kind { REGULAR, DIRECTORY, DELETED };  // the last one hides a file of the host

struct file {
	struct file *next;
	char *path;
	enum kind kind;
	int id;
	dev_t device;
	ino_t inode;
	int uses;  // one for its name and one for each time it is open
	uint8_t *data;
	size_t size, capacity;
};

static struct file root = {.path = "/", .kind = DIRECTORY, .uses = 1}, *files = &root;

static int last_id;

struct opened {
	char *path;
	struct file *file;  // NULL if it is one of the host's
	bool is_directory;
	int flags, last_id;
	size_t position, skip;  // directory cookies count entries in the combined listing
	long host;  // the number the host gave, and where the host is in that file
	size_t host_position;
	char *names;  // what the host has in a directory, and how much of it was listed
	size_t names_size, at;
	struct jam_pipe *in, *out;  // it is an end of a pipe, or of two
	int numbers;  // how many it has: dup gives it another one
};

static struct opened *opened[JAM_MAX_OPEN];  // by number

static char current[PATH_MAX] = "/";  // directory

static long host_open(const char *path) {
	return host_syscall(SYS_openat, AT_FDCWD, (long)path, O_RDONLY, 0, 0, 0);
}

static void host_close(long fd) {
	if (fd >= 0) host_syscall(SYS_close, fd, 0, 0, 0, 0, 0);
}

static long host_stat(const char *path, struct stat *st) {
	long error = host_syscall(SYS_newfstatat, AT_FDCWD, (long)path, (long)st, 0, 0, 0);
	// On a network this is the 32 MB of a file's block there, and programs take it as the size for a buffer
	if (!error) st->st_blksize = 4096;
	return error;
}

static struct opened *by_fd(long fd) {
	if (fd < FIRST_FD || fd >= FIRST_FD + JAM_MAX_OPEN) return NULL;
	return opened[fd - FIRST_FD];
}

bool jam_file_open(long fd) { return by_fd(fd) != NULL; }

static long status(const char *path, struct stat *st);

// "/a/./b/../c" and, in the root directory, "a/c" are the same file
static long absolute(char out[PATH_MAX], long directory, const char *path, bool mkdir) {
	if (!path) return -EFAULT;
	if (!*path) return -ENOENT;
	if (strnlen(path, PATH_MAX) == PATH_MAX) return -ENAMETOOLONG;
	size_t len = 0;
	if (*path != '/') {
		const struct opened *o = directory == AT_FDCWD ? NULL : by_fd(directory);
		if (!o && directory != AT_FDCWD) return -EBADF;
		if (o && !o->is_directory) return -ENOTDIR;
		strcpy(out, o ? o->path : current);
		len = out[1] ? strlen(out) : 0;
	}
	while (*path) {
		size_t part = strcspn(path, "/");
		if (part == 2 && !strncmp(path, "..", 2)) {
			while (len && out[--len] != '/') {}
		} else if (part && !(part == 1 && *path == '.')) {
			if (part > NAME_MAX || len + part + 2 > PATH_MAX) return -ENAMETOOLONG;
			out[len++] = '/';
			memcpy(out + len, path, part);
			len += part;
			if (path[part] && !(mkdir && !path[part + strspn(path + part, "/")])) {
				struct stat st;
				out[len] = 0;
				long error = status(out, &st);
				// musl's tmpfile and programs such as LevelDB use /tmp even with an empty root.
				if (error == -ENOENT && !strcmp(out, "/tmp")) error = 0, st.st_mode = S_IFDIR;
				if (error) return error;
				if (!S_ISDIR(st.st_mode)) return -ENOTDIR;
			}
		}
		path += part + (path[part] == '/');
	}
	if (!len) out[len++] = '/';
	out[len] = 0;
	return 0;
}

static struct file *find(const char *path) {
	struct file *file = files;
	while (file && strcmp(file->path, path)) file = file->next;
	return file;
}

static void add(struct file *file) {
	struct file **place = &files;
	while (*place) place = &(*place)->next;
	file->id = ++last_id, file->next = NULL;
	*place = file;
}

static struct file *create(const char *path, enum kind kind) {
	struct file *file = calloc(1, sizeof *file);
	if (!file) return NULL;
	if (!(file->path = strdup(path))) { free(file); return NULL; }
	file->kind = kind, file->uses = 1;
	add(file);
	file->device = 1, file->inode = file->id;
	return file;
}

static void release(struct file *file) {
	if (--file->uses) return;
	free(file->data), free(file->path), free(file);
}

static void take_out(struct file *file) {
	struct file **place = &files;
	while (*place != file) place = &(*place)->next;
	*place = file->next;
	release(file);
}

static bool reserve(struct file *file, size_t size) {
	if (size > UINT32_MAX) return false;
	if (size <= file->capacity) return true;
	size_t capacity = size + size / 2 + 4096;
	uint8_t *data = realloc(file->data, capacity);
	if (!data) return false;
	memset(data + file->capacity, 0, capacity - file->capacity);
	file->data = data, file->capacity = capacity;
	return true;
}

static long truncate_to(struct file *file, size_t size) {
	if ((long)size < 0) return -EINVAL;
	if (!file) return -ENOSPC;
	if (!reserve(file, size)) return -ENOSPC;
	if (size < file->size) memset(file->data + size, 0, file->size - size);
	file->size = size;
	return 0;
}

static long describe(const struct file *file, struct stat *st) {
	*st = (struct stat){.st_mode = file->kind == DIRECTORY ? S_IFDIR | 0755 : S_IFREG | 0644, .st_nlink = 1, .st_dev = file->device, .st_ino = file->inode,
		.st_size = file->size, .st_blksize = 4096, .st_blocks = (file->size + 511) / 512};
	return 0;
}

static long status(const char *path, struct stat *st) {
	const struct file *file = find(path);
	if (!file) return host_stat(path, st);
	return file->kind == DELETED ? -ENOENT : describe(file, st);
}

static long read_at(struct opened *o, void *to, size_t size, size_t position) {
	if ((long)position < 0) return -EINVAL;
	if (o->is_directory) return -EISDIR;
	if ((o->flags & O_ACCMODE) == O_WRONLY) return -EBADF;
	if (o->file) {
		size_t left = position < o->file->size ? o->file->size - position : 0;
		if (size > left) size = left;
		if (size) memcpy(to, o->file->data + position, size);
		return size;
	}
	if (!size) return 0;
	if (o->host_position != position) {
		long moved = host_syscall(SYS_lseek, o->host, position, SEEK_SET, 0, 0, 0);
		if (moved < 0) return moved;
	}
	long got = host_syscall(SYS_read, o->host, (long)to, size, 0, 0, 0);
	o->host_position = position + (got > 0 ? got : 0);
	return got;
}

static long write_at(struct opened *o, const void *from, size_t size, size_t position) {
	if ((o->flags & O_ACCMODE) == O_RDONLY) return -EBADF;
	if ((long)position < 0) return -EINVAL;
	if (!size) return 0;
	if (size > LONG_MAX - position) return -EFBIG;
	if (!reserve(o->file, position + size)) return -ENOSPC;
	memcpy(o->file->data + position, from, size);
	if (position + size > o->file->size) o->file->size = position + size;
	return size;
}

static long transfer(struct opened *o, const struct iovec *parts, int count, bool write) {
	if (count < 0 || count > IOV_MAX) return -EINVAL;
	long total = 0;
	if (write && o->file && o->flags & O_APPEND) o->position = o->file->size;
	for (int i = 0; i < count; i++) {
		long done = write ? write_at(o, parts[i].iov_base, parts[i].iov_len, o->position)
			: read_at(o, parts[i].iov_base, parts[i].iov_len, o->position);
		if (done < 0) return total ? total : done;
		total += done, o->position += done;
		if ((size_t)done < parts[i].iov_len) break;
	}
	return total;
}

static long seek(struct opened *o, long offset, int whence) {
	if (o->is_directory) {
		if (whence == SEEK_CUR && !offset) return o->position;
		if (whence != SEEK_SET || offset < 0) return -EINVAL;
		o->last_id = last_id;
		o->position = o->host_position = o->at = 0;
		o->skip = offset;
		return offset;
	}
	if (whence != SEEK_SET && whence != SEEK_CUR && whence != SEEK_END && whence != SEEK_DATA && whence != SEEK_HOLE)
		return -EINVAL;
	if (whence == SEEK_END || whence == SEEK_DATA || whence == SEEK_HOLE) {
		if (!o->file) {
			long size = host_syscall(SYS_lseek, o->host, 0, SEEK_END, 0, 0, 0);
			if (size < 0) return size;
			o->host_position = size;
		}
		size_t size = o->file ? o->file->size : o->host_position;
		if (whence != SEEK_END) {
			if ((size_t)offset >= size) return -ENXIO;
			return o->position = whence == SEEK_DATA ? (size_t)offset : size;
		}
	}
	long base = whence == SEEK_SET ? 0 : whence == SEEK_CUR ? o->position : o->file ? o->file->size : o->host_position;
	if (offset < -base) return -EINVAL;
	if (offset > LONG_MAX - base) return -EOVERFLOW;
	return o->position = base + offset;
}

// The name of a file in a directory, or NULL if it is somewhere else
static const char *name_in(const char *directory, const char *path) {
	size_t length = directory[1] ? strlen(directory) : 0;
	if (strncmp(path, directory, length) || path[length] != '/') return NULL;
	const char *name = path + length + 1;
	return *name && !strchr(name, '/') ? name : NULL;
}

// The host answers EINVAL, and loses its place, if it has more names than fit: it is asked again with more room
static long read_directory(struct opened *o) {
	size_t room = 4096, size = 0;
	for (;;) {
		char *names = realloc(o->names, room);
		if (!names) return -ENOMEM;
		o->names = names;
		long got = room - size < 64 ? -EINVAL : host_syscall(SYS_getdents64, o->host, (long)names + size, room - size, 0, 0, 0);
		if (got > 0) { size += got; continue; }
		if (got != -EINVAL || room >= 1 << 24) {
			if (got) return got;
			host_close(o->host);
			o->host = -1, o->names_size = size;
			return 0;
		}
		host_close(o->host);
		o->host = host_open(o->path);
		if (o->host < 0) return o->host;
		room *= 2, size = 0;
	}
}

static long list(struct opened *o, char *to, size_t room) {
	static char path[PATH_MAX];
	if (!o->is_directory) return -ENOTDIR;
	size_t used = 0;
	if (!o->position) o->last_id = last_id;  // what is created from now on does not appear
	if (o->host >= 0) {
		long error = read_directory(o);
		if (error) return error;
	}
	for (; o->at < o->names_size; o->at += ((struct dirent *)(o->names + o->at))->d_reclen) {
		const struct dirent *entry = (struct dirent *)(o->names + o->at);
		size_t length = o->path[1] ? strlen(o->path) : 0;
		if (!strcmp(entry->d_name, ".") || !strcmp(entry->d_name, "..") || length + strlen(entry->d_name) + 2 > PATH_MAX) continue;
		memcpy(path, o->path, length), path[length] = '/', strcpy(path + length + 1, entry->d_name);
		if (find(path)) continue;
		if (o->position >= o->skip) {
			if (used + entry->d_reclen > room) return used ? (long)used : -EINVAL;
			struct dirent *copy = memcpy(to + used, entry, entry->d_reclen);
			copy->d_off = o->position + 1;
			used += entry->d_reclen;
		}
		o->host_position = ++o->position;
	}
	if (used) return used;
	size_t at = o->host_position;
	for (const struct file *file = files; file; file = file->next) {
		const char *name = name_in(o->path, file->path);
		if (!name || file->kind == DELETED || file->id > o->last_id || ++at <= o->position) continue;
		if (at <= o->skip) { o->position = at; continue; }
		size_t size = (offsetof(struct dirent, d_name) + strlen(name) + 8) & -8;
		if (used + size > room) return used ? (long)used : -EINVAL;
		struct dirent *entry = (struct dirent *)(to + used);
		entry->d_ino = file->inode;
		entry->d_off = o->position = at;
		entry->d_reclen = size;
		entry->d_type = file->kind == DIRECTORY ? DT_DIR : DT_REG;
		strcpy(entry->d_name, name);
		used += size;
	}
	return used;
}

// The program's own copy of a file. One of the host's is copied the first time it is to be written.
static struct file *own(const char *path, bool empty) {
	struct file *file = find(path);
	if (file) {
		file->kind = REGULAR;
		if (empty) truncate_to(file, 0);
		return file;
	}
	struct stat st;
	bool existed = !host_stat(path, &st);
	struct opened source = {.host = empty ? -1 : host_open(path)};
	if (!empty && source.host < 0) return NULL;
	if (!(file = create(path, REGULAR))) { host_close(source.host); return NULL; }
	for (long got = source.host >= 0; got > 0; file->size += got) {
		got = reserve(file, file->size + CHUNK) ? read_at(&source, file->data + file->size, CHUNK, file->size) : -ENOSPC;
		if (got >= 0) continue;
		take_out(file);
		file = NULL;
		break;
	}
	host_close(source.host);
	if (file && existed) {
		file->device = st.st_dev, file->inode = st.st_ino;
		// Existing readers keep their offsets and now see writes through any descriptor.
		for (int i = 0; i < JAM_MAX_OPEN; i++) {
			struct opened *o = opened[i];
			if (!o || o->file || strcmp(o->path, path)) continue;
			host_close(o->host);
			o->host = -1, o->file = file, file->uses++;
		}
	}
	return file;
}

// The lowest number that is free from this one on
static long free_number(long least) {
	for (long fd = least < FIRST_FD ? FIRST_FD : least; fd < FIRST_FD + JAM_MAX_OPEN; fd++) if (!opened[fd - FIRST_FD]) return fd;
	return -EMFILE;
}

static struct opened *take_number(long fd, struct opened value) {
	struct opened *o = malloc(sizeof *o);
	if (!o) return NULL;
	*o = value, o->numbers = 1;
	return opened[fd - FIRST_FD] = o;
}

static long open_path(const char *path, int flags) {
	long fd = free_number(0);
	if (fd < 0) return fd;
	struct stat st;
	bool exists = !status(path, &st), is_directory = exists && S_ISDIR(st.st_mode), writes = (flags & O_ACCMODE) != O_RDONLY;
	if (!exists && !(flags & O_CREAT)) return -ENOENT;
	if (exists && flags & O_CREAT && flags & O_EXCL) return -EEXIST;
	if (is_directory && (writes || (flags & (O_CREAT | O_TRUNC)))) return -EISDIR;
	if (!is_directory && flags & O_DIRECTORY) return -ENOTDIR;
	bool copy = !exists || writes || (flags & O_TRUNC);
	struct file *file = copy ? own(path, !exists || flags & O_TRUNC) : find(path);
	if (!file && copy) return -ENOSPC;
	long host = file && !is_directory ? -1 : host_open(path);
	if (!file && host < 0) return host;
	char *name = strdup(path);
	if (!name || !take_number(fd, (struct opened){.path = name, .file = file, .is_directory = is_directory, .flags = flags,
		.host = host, .last_id = last_id})) {
		host_close(host), free(name);
		return -ENOMEM;
	}
	if (file) file->uses++;
	return fd;
}

static long close_number(long fd) {
	struct opened *o = by_fd(fd);
	if (!o) return -EBADF;
	opened[fd - FIRST_FD] = NULL;
	if (--o->numbers) return 0;
	if (o->in || o->out) jam_pipe_close(o->in, o->out);
	if (o->file) release(o->file);
	host_close(o->host);
	free(o->names), free(o->path), free(o);
	return 0;
}

static long duplicate(long from, long to) {
	struct opened *o = by_fd(from);
	if (!o) return -EBADF;
	if (to < FIRST_FD || to >= FIRST_FD + JAM_MAX_OPEN) return to < 0 || to >= FIRST_FD ? -EBADF : -ENOSYS;  // the console stays
	if (by_fd(to) == o) return to;
	close_number(to);
	opened[to - FIRST_FD] = o, o->numbers++;
	return to;
}

static long duplicate_from(long from, long least) {
	if (least < 0 || least >= FIRST_FD + JAM_MAX_OPEN) return -EINVAL;
	long to = by_fd(from) ? free_number(least) : -EBADF;
	return to < 0 ? to : duplicate(from, to);
}

long jam_pipe_open(int numbers[2], int flags, bool sockets) {
	if (!numbers) return -EFAULT;
	if (flags & ~(O_NONBLOCK | O_CLOEXEC)) return -EINVAL;
	long first = free_number(0), second = first < 0 ? first : free_number(first + 1);
	if (second < 0) return second;
	struct jam_pipe *pipe = jam_pipe_new(), *back = sockets ? jam_pipe_new() : NULL;
	char *names[2] = {strdup("pipe"), strdup("pipe")};
	if (pipe && (back || !sockets) && names[0] && names[1] &&
		take_number(first, (struct opened){.path = names[0], .host = -1, .flags = flags | (sockets ? O_RDWR : O_RDONLY), .in = pipe, .out = back})) {
		if (take_number(second, (struct opened){.path = names[1], .host = -1, .flags = flags | (sockets ? O_RDWR : O_WRONLY), .in = back, .out = pipe})) {
			numbers[0] = first, numbers[1] = second;
			return 0;
		}
		free(opened[first - FIRST_FD]);
		opened[first - FIRST_FD] = NULL;
	}
	free(names[0]), free(names[1]), free(pipe), free(back);
	return -ENOMEM;
}

bool jam_pipe_ends(long fd, struct jam_pipe **in, struct jam_pipe **out, int *flags) {
	struct opened *o = by_fd(fd);
	if (!o) return false;
	*in = o->in, *out = o->out, *flags = o->flags;
	return true;
}

static long pipe_call(struct opened *o, long n, const long args[6]) {
	bool nonblock = o->flags & O_NONBLOCK, write = n == SYS_write || n == SYS_writev;
	const struct iovec one = {(void *)args[1], args[2]}, *parts = n == SYS_readv || n == SYS_writev ? (const struct iovec *)args[1] : &one;
	struct jam_pipe *in = o->in, *out = o->out;
	long total = 0;
	switch (n) {
	case SYS_read: case SYS_write: case SYS_readv: case SYS_writev:
		for (long i = 0; i < (parts == &one ? 1 : args[2]); i++) {
			// Only the first part to be read waits
			long done = write ? jam_pipe_write(out, parts[i].iov_base, parts[i].iov_len, nonblock)
				: jam_pipe_read(in, parts[i].iov_base, parts[i].iov_len, nonblock || total, false);
			if (done < 0) return total ? total : done;
			total += done;
			if ((size_t)done < parts[i].iov_len) break;
		}
		return total;
	case SYS_fstat:
		*(struct stat *)args[1] = (struct stat){.st_mode = (in && out ? S_IFSOCK : S_IFIFO) | 0600, .st_nlink = 1, .st_dev = 2,
			.st_ino = (uintptr_t)o, .st_blksize = 4096, .st_size = 0};
		return 0;
	case SYS_ioctl:
		if (args[1] == FIONREAD) { *(int *)args[2] = jam_pipe_size(in); return 0; }
		if (args[1] != FIONBIO) return -ENOTTY;
		o->flags = (o->flags & ~O_NONBLOCK) | (*(int *)args[2] ? O_NONBLOCK : 0);
		return 0;
	case SYS_ftruncate: case SYS_fsync: case SYS_fdatasync: return -EINVAL;
	default: return -ESPIPE;  // it has no positions
	}
}

// Copies a part of a file to another one. Both can be the same.
static long copy(struct opened *to, struct opened *from, off_t *to_place, off_t *from_place, size_t size) {
	if (from->is_directory || to->is_directory) return -EISDIR;
	if (to->in || to->out || from->in || from->out) return -EINVAL;
	if ((to->flags & O_ACCMODE) == O_RDONLY || (from->flags & O_ACCMODE) == O_WRONLY || to->flags & O_APPEND) return -EBADF;
	size_t in = from_place ? *from_place : (off_t)from->position, out = to_place ? *to_place : (off_t)to->position, done = 0;
	if ((long)in < 0 || (long)out < 0) return -EINVAL;
	if (from->file == to->file && in < out + size && out < in + size) return -EINVAL;
	while (done < size) {
		size_t part = size - done < CHUNK ? size - done : CHUNK;
		// The end of the file is only known when it comes
		if (!reserve(to->file, out + part)) return done ? (long)done : -ENOSPC;
		long got = read_at(from, to->file->data + out, part, in);
		if (got < 0 && !done) return got;
		if (got <= 0) break;
		in += got, out += got, done += got;
		if (out > to->file->size) to->file->size = out;
	}
	*(from_place ? from_place : (off_t *)&from->position) = in;
	*(to_place ? to_place : (off_t *)&to->position) = out;
	return done;
}

// Who has the file open can still use it
static long remove_name(const char *path) {
	struct file *file = find(path);
	struct stat st;
	if (!host_stat(path, &st) && !create(path, DELETED)) return -ENOSPC;
	if (file) take_out(file);
	return 0;
}

static long delete(const char *path, bool is_directory, bool as_directory) {
	if (is_directory != as_directory) return is_directory ? -EISDIR : -ENOTDIR;
	if (!strcmp(path, "/")) return -EBUSY;
	if (is_directory) {
		static struct dirent names[2];
		long fd = open_path(path, O_RDONLY);
		if (fd < 0) return fd;
		long size = list(by_fd(fd), (char *)names, sizeof names);
		close_number(fd);
		if (size) return size < 0 ? size : -ENOTEMPTY;
	}
	return remove_name(path);
}

static long rename_to(const char *from, const char *to) {
	struct stat st;
	if (!strcmp(from, to)) return 0;
	if (!status(to, &st) && S_ISDIR(st.st_mode)) return -EISDIR;
	struct file *file = own(from, false), *old = find(to);
	if (!file) return -ENOSPC;
	char *name = strdup(to);
	if (!name) return -ENOMEM;
	file->uses++;
	long error = remove_name(from);
	if (error) { release(file); free(name); return error; }
	if (old) take_out(old);
	free(file->path);
	file->path = name;
	add(file);
	return 0;
}

// These calls never yield to another thread. Keep PATH_MAX buffers off small pthread stacks.
static long by_path(long n, const long args[6]) {
	static char path[PATH_MAX], other[PATH_MAX];
	struct stat st;
	bool alone = n == SYS_chdir || n == SYS_truncate;
	const char *given = (const char *)args[alone ? 0 : 1];
	if (!given) return n == SYS_utimensat ? (by_fd(args[0]) ? 0 : -EBADF) : -EFAULT;
	long error = absolute(path, alone ? AT_FDCWD : args[0], given, n == SYS_mkdirat);
	if (error) return error;
	if (n == SYS_openat) return open_path(path, args[2]);
	error = status(path, &st);
	if (n == SYS_mkdirat) {
		if (!error) return -EEXIST;
		if (error != -ENOENT) return error;
		struct file *old = find(path);
		if (!create(path, DIRECTORY)) return -ENOSPC;
		if (old) take_out(old);
		return 0;
	}
	if (error) return error;
	switch (n) {
	case SYS_newfstatat: *(struct stat *)args[2] = st; return 0;
	case SYS_unlinkat: return delete(path, S_ISDIR(st.st_mode), args[2] & AT_REMOVEDIR);
	case SYS_renameat2:
		if (S_ISDIR(st.st_mode)) return -EXDEV;
		error = absolute(other, args[2], (const char *)args[3], false);
		return error ? error : rename_to(path, other);
	case SYS_readlinkat: return -EINVAL;  // it is not a link
	case SYS_truncate: return args[1] < 0 ? -EINVAL : S_ISDIR(st.st_mode) ? -EISDIR : truncate_to(own(path, false), args[1]);
	case SYS_chdir:
		if (!S_ISDIR(st.st_mode)) return -ENOTDIR;
		strcpy(current, path);
		return 0;
	default: return 0;  // permissions and dates
	}
}

static long by_number(long n, const long args[6]) {
	struct opened *o = by_fd(args[0]);
	const struct iovec one = {(void *)args[1], args[2]}, *parts = (const struct iovec *)args[1];
	if (!o) return -EBADF;
	if ((o->in || o->out) && n != SYS_close && n != SYS_fcntl) return pipe_call(o, n, args);
	switch (n) {
	case SYS_read: return transfer(o, &one, 1, false);
	case SYS_write: return transfer(o, &one, 1, true);
	case SYS_readv: return transfer(o, parts, args[2], false);
	case SYS_writev: return transfer(o, parts, args[2], true);
	case SYS_pread64: return read_at(o, (void *)args[1], args[2], args[3]);
	case SYS_pwrite64: return write_at(o, (const void *)args[1], args[2], args[3]);
	case SYS_lseek: return seek(o, args[1], args[2]);
	case SYS_getdents64: return list(o, (char *)args[1], args[2]);
	case SYS_ftruncate: return (o->flags & O_ACCMODE) == O_RDONLY ? -EBADF : truncate_to(o->file, args[1]);
	case SYS_fstat: return o->file ? describe(o->file, (struct stat *)args[1]) : host_stat(o->path, (struct stat *)args[1]);
	case SYS_close: return close_number(args[0]);
	case SYS_ioctl: return -ENOTTY;
	case SYS_fcntl:
		switch (args[1]) {
		case F_GETLK:
			if (!args[2]) return -EFAULT;
			((struct flock *)args[2])->l_type = F_UNLCK;  // only one process
			return 0;
		case F_SETLK: case F_SETLKW: return 0;
		case F_GETFD: return o->flags & O_CLOEXEC ? FD_CLOEXEC : 0;
		case F_SETFD: o->flags = (o->flags & ~O_CLOEXEC) | (args[2] & FD_CLOEXEC ? O_CLOEXEC : 0); return 0;
		case F_GETFL: return o->flags & (O_ACCMODE | O_APPEND | O_NONBLOCK);
		case F_SETFL: o->flags = (o->flags & ~(O_APPEND | O_NONBLOCK)) | (args[2] & (O_APPEND | O_NONBLOCK)); return 0;
		case F_DUPFD: case F_DUPFD_CLOEXEC: return duplicate_from(args[0], args[2]);
		default: return -EINVAL;
		}
	default: return 0;  // permissions, and nothing to wait for
	}
}

long jam_files_map(void *to, size_t size, long fd, size_t offset) {
	struct opened *o = by_fd(fd);
	if (!o) return -EBADF;
	if (o->is_directory || o->in || o->out) return -ENODEV;
	if ((o->flags & O_ACCMODE) == O_WRONLY) return -EACCES;
	long got = 1;
	for (size_t done = 0; done < size && got > 0; done += got) {
		got = read_at(o, (char *)to + done, size - done, offset + done);
		if (got < 0) return got;
	}
	return 0;
}

bool jam_files_syscall(long n, const long args[6], long *result) {
	switch (n) {
	case SYS_openat: case SYS_newfstatat: case SYS_faccessat: case SYS_faccessat2: case SYS_unlinkat: case SYS_renameat2:
	case SYS_mkdirat: case SYS_readlinkat: case SYS_fchmodat: case SYS_fchownat: case SYS_utimensat: case SYS_chdir:
	case SYS_truncate:
		*result = by_path(n, args);
		return true;
	case SYS_read: case SYS_write: case SYS_readv: case SYS_writev: case SYS_pread64: case SYS_pwrite64: case SYS_lseek:
	case SYS_getdents64: case SYS_ftruncate: case SYS_fstat: case SYS_close: case SYS_ioctl: case SYS_fcntl: case SYS_fsync:
	case SYS_fdatasync: case SYS_fchmod: case SYS_fchown:
		*result = by_number(n, args);
		return true;
	case SYS_dup: *result = duplicate_from(args[0], 0); return true;
	case SYS_dup3: *result = args[0] == args[1] ? -EINVAL : duplicate(args[0], args[1]); return true;
	case SYS_copy_file_range: case SYS_sendfile: {
		bool send = n == SYS_sendfile;  // it has the output first
		struct opened *from = by_fd(args[send]), *to = by_fd(args[send ? 0 : 2]);
		if (!from || !to) *result = args[send] <= 2 || args[send ? 0 : 2] <= 2 ? -EINVAL : -EBADF;
		else if (send) *result = copy(to, from, NULL, (off_t *)args[2], args[3]);
		else *result = copy(to, from, (off_t *)args[3], (off_t *)args[1], args[4]);
		return true;
	}
	case SYS_getcwd:
		if (strlen(current) >= (size_t)args[1]) *result = -ERANGE;
		else strcpy((char *)args[0], current), *result = strlen(current) + 1;
		return true;
	default: return false;
	}
}
