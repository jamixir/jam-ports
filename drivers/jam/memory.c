// Copies and fills in long blocks. A load or store takes 25 gas, and musl moves 16 bytes between
// one branch and the next; here up to 128 bytes travel at the same time.
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Or the compiler would turn these loops into calls to the functions they are in
#define NOT_ITSELF __attribute__((no_builtin("memcpy", "memmove", "memset", "memcmp", "bcmp")))
#define INLINE static inline __attribute__((always_inline))

typedef uint64_t __attribute__((aligned(1), may_alias)) word;
typedef uint32_t __attribute__((aligned(1), may_alias)) half;

// Reads everything before it writes, so that source and destination can overlap
INLINE void copy_32(uint8_t *to, const uint8_t *from) {
	const word *f = (const word *)from;
	word *t = (word *)to;
	uint64_t a = f[0], b = f[1], c = f[2], d = f[3];
	t[0] = a, t[1] = b, t[2] = c, t[3] = d;
}

// Both ends, which overlap if there are fewer than 32 bytes
INLINE void copy_up_to_32(uint8_t *to, const uint8_t *from, size_t n) {
	if (n >= 16) {
		const word *f = (const word *)from, *f_end = (const word *)(from + n);
		word *t = (word *)to, *t_end = (word *)(to + n);
		uint64_t a = f[0], b = f[1], c = f_end[-2], d = f_end[-1];
		t[0] = a, t[1] = b, t_end[-2] = c, t_end[-1] = d;
	} else if (n >= 8) {
		uint64_t a = *(const word *)from, b = *(const word *)(from + n - 8);
		*(word *)to = a, *(word *)(to + n - 8) = b;
	} else if (n >= 4) {
		uint32_t a = *(const half *)from, b = *(const half *)(from + n - 4);
		*(half *)to = a, *(half *)(to + n - 4) = b;
	} else if (n) {
		uint8_t a = from[0], b = from[n / 2], c = from[n - 1];
		to[0] = a, to[n / 2] = b, to[n - 1] = c;
	}
}

INLINE void copy_forwards(uint8_t *to, const uint8_t *from, size_t n) {
	for (; n > 128; n -= 128, to += 128, from += 128) {
		copy_32(to, from);
		copy_32(to + 32, from + 32);
		copy_32(to + 64, from + 64);
		copy_32(to + 96, from + 96);
	}
	for (; n > 32; n -= 32, to += 32, from += 32) copy_32(to, from);
	copy_up_to_32(to, from, n);
}

NOT_ITSELF void *memcpy(void *restrict to, const void *restrict from, size_t n) {
	copy_forwards(to, from, n);
	return to;
}

NOT_ITSELF void *memmove(void *to, const void *from, size_t n) {
	uint8_t *t = to;
	const uint8_t *f = from;
	if ((uintptr_t)t - (uintptr_t)f >= n) {
		copy_forwards(t, f, n);
		return to;
	}
	// The destination starts inside the source: from the end to the start
	for (; n > 128; n -= 128) {
		copy_32(t + n - 32, f + n - 32);
		copy_32(t + n - 64, f + n - 64);
		copy_32(t + n - 96, f + n - 96);
		copy_32(t + n - 128, f + n - 128);
	}
	for (; n > 32; n -= 32) copy_32(t + n - 32, f + n - 32);
	copy_up_to_32(t, f, n);
	return to;
}

NOT_ITSELF void *memset(void *to, int byte, size_t n) {
	uint8_t *t = to;
	uint64_t value = (uint8_t)byte * 0x0101010101010101ull;
	for (; n >= 128; n -= 128, t += 128) {
#pragma clang loop unroll(full)
		for (int i = 0; i < 16; i++) ((word *)t)[i] = value;
	}
	for (; n >= 16; n -= 16, t += 16) ((word *)t)[0] = value, ((word *)t)[1] = value;
	if (n >= 8) *(word *)t = value, *(word *)(t + n - 8) = value;
	else if (n >= 4) *(half *)t = value, *(half *)(t + n - 4) = value;
	else if (n) t[0] = value, t[n / 2] = value, t[n - 1] = value;
	return to;
}

NOT_ITSELF int memcmp(const void *a, const void *b, size_t n) {
	const uint8_t *x = a, *y = b;
	for (; n >= 8; n -= 8, x += 8, y += 8) {
		uint64_t p = *(const word *)x, q = *(const word *)y;
		if (p != q) return __builtin_bswap64(p) < __builtin_bswap64(q) ? -1 : 1;
	}
	for (; n; n--, x++, y++)
		if (*x != *y) return *x - *y;
	return 0;
}
