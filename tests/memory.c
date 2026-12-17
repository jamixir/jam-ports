// Compares drivers/jam/memory.c with simple loops, for every size and overlap that matters.
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define SIZE 1200
static uint8_t data[SIZE], got[SIZE], expected[SIZE];

static void check(const char *name, int a, int b, int c) {
	for (int i = 0; i < SIZE; i++)
		if (got[i] != expected[i]) printf("%s(%d, %d, %d) is wrong at %d\n", name, a, b, c, i), exit(1);
}

int main(void) {
	void *(*volatile copy)(void *, const void *, size_t) = memcpy, *(*volatile move)(void *, const void *, size_t) = memmove;
	void *(*volatile set)(void *, int, size_t) = memset;
	int (*volatile compare)(const void *, const void *, size_t) = memcmp;
	long cases = 0;
	for (int i = 0; i < SIZE; i++) data[i] = rand();
	for (int n = 0; n < 420; n = n < 140 ? n + 1 : n + 37) {
		for (int from = 400; from < 409; from++) {
			for (int to = from - 300; to < from + 300; to += to > from - 20 && to < from + 20 ? 1 : 23) {
				for (int i = 0; i < SIZE; i++) got[i] = expected[i] = data[i];
				for (int i = 0; i < n; i++) expected[to + i] = data[from + i];
				if (move(got + to, got + from, n) != got + to) return puts("memmove returns something else"), 1;
				check("memmove", to, from, n);
				cases++;
			}
			for (int i = 0; i < SIZE; i++) got[i] = expected[i] = 7;
			for (int i = 0; i < n; i++) expected[300 + i] = data[from + i];
			if (copy(got + 300, data + from, n) != got + 300) return puts("memcpy returns something else"), 1;
			check("memcpy", 300, from, n);
			for (int i = 0; i < n; i++) expected[from + i] = 0xe1;
			if (set(got + from, 0x3e1, n) != got + from) return puts("memset returns something else"), 1;
			check("memset", from, 0, n);
			for (int i = 0; i < SIZE; i++) got[i] = data[i];
			if (compare(got + from, data + from, n)) return puts("memcmp: equal data differ"), 1;
			for (int i = 0; i < n; i += 1 + n / 20) {
				got[from + i] ^= 0x81;
				int sign = got[from + i] < data[from + i] ? -1 : 1, result = compare(got + from, data + from, n);
				if ((result > 0) - (result < 0) != sign) return printf("memcmp is wrong at %d of %d\n", i, n), 1;
				got[from + i] ^= 0x81;
			}
			cases += 3;
		}
	}
	printf("%ld cases right\n", cases);
	return 0;
}
