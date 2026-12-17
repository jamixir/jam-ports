#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Every system call of libc comes here first
long jam_syscall(long n, long a, long b, long c, long d, long e, long f);
long host_syscall(long n, long a, long b, long c, long d, long e, long f);
// Each of these answers a system call if it is its business, and is false if it is not.
bool jam_console_syscall(long n, const long args[6], long *result);
bool jam_file_open(long fd);
bool jam_files_syscall(long n, const long args[6], long *result);
bool jam_threads_syscall(long n, const long args[6], long *result);
bool jam_pipes_syscall(long n, const long args[6], long *result);

// Each end of a pipe, or of a pair of sockets, which are two pipes, is an open file
struct jam_pipe;
struct jam_pipe *jam_pipe_new(void);
void jam_pipe_close(struct jam_pipe *in, struct jam_pipe *out);
int jam_pipe_events(const struct jam_pipe *in, const struct jam_pipe *out);
size_t jam_pipe_size(const struct jam_pipe *in);
long jam_pipe_read(struct jam_pipe *pipe, uint8_t *to, size_t size, bool nonblock, bool peek);
long jam_pipe_write(struct jam_pipe *pipe, const uint8_t *from, size_t size, bool nonblock);
long jam_pipes_wait(uint64_t ns);  // until any of them changes, or this time
long jam_pipe_open(int numbers[2], int flags, bool sockets);
bool jam_pipe_ends(long fd, struct jam_pipe **in, struct jam_pipe **out, int *flags);

#define JAM_MAX_OPEN 256  // files at the same time
// Copies a part of an open file to memory. 0 or an error.
long jam_files_map(void *to, size_t size, long fd, size_t offset);

uint64_t jam_clock_now(void);  // without moving it
void jam_clock_move(uint64_t ns);
// Called with the new time whenever the clock moves.
extern void (*jam_clock_moved)(uint64_t now);

struct timespec;
long jam_duration(const struct timespec *time, uint64_t *ns);
long jam_thread_sleep(uint64_t ns);
long jam_sleep(uint64_t ns);
bool jam_thread_is_last(void);  // all the others wait for this one
