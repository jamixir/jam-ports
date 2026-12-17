// Prints a digest of many floating-point results, from C's own operators. On any machine that
// follows IEEE 754 the output has to be the same, so compare a PC's with the PVM's.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint64_t state = 88172645463325252ull, digest;
static uint64_t next(void) { return state ^= state << 13, state ^= state >> 7, state ^= state << 17; }
static void add(uint64_t x) { digest = (digest ^ x) * 0x100000001b3ull, digest ^= digest >> 29; }
static void add_double(double x) { uint64_t i; memcpy(&i, &x, 8); add(x != x ? 1 : i); }
static void add_float(float x) { uint32_t i; memcpy(&i, &x, 4); add(x != x ? 1 : i); }

static double pick_double(void) {
	uint64_t a = next(), choice = next();
	if (choice & 3) a = (a & 0x800fffffffffffffull) | (1023 - 40 + (choice >> 8) % 80) << 52;
	if (!(choice & 0x1c)) a &= 1ull << 63;
	double x;
	memcpy(&x, &a, 8);
	return x;
}
static float pick_float(void) {
	uint32_t a = next(), choice = next();
	if (choice & 3) a = (a & 0x807fffffu) | (127 - 20 + (choice >> 8) % 40) << 23;
	if (!(choice & 0x1c)) a &= 1u << 31;
	float x;
	memcpy(&x, &a, 4);
	return x;
}

int main(void) {
	for (int round = 0; round < 20; round++) {
		for (int i = 0; i < 2000; i++) {
			volatile double a = pick_double(), b = pick_double();
			volatile float c = pick_float(), d = pick_float();
			volatile int64_t n = (int64_t)next() >> (next() & 63);
			add_double(a * b), add_double(a + b), add_double(a - b), add_double(a / b);
			add_float(c * d), add_float(c + d), add_float(c - d), add_float(c / d);
			add(a < b), add(a <= b), add(a > b), add(a >= b), add(a == b), add(a != b);
			add(c < d), add(c <= d), add(c > d), add(c >= d), add(c == d), add(c != d);
			add_double(c), add_float(a);
			add_double((int32_t)n), add_double(n), add_double((uint32_t)n), add_double((uint64_t)n);
			add_float((int32_t)n), add_float(n), add_float((uint32_t)n), add_float((uint64_t)n);
			if (fabs(a) < 0x1p31) add((uint64_t)(int32_t)a);
			if (fabs(a) < 0x1p63) add((uint64_t)(int64_t)a);
			if (fabsf(c) < 0x1p31f) add((uint64_t)(int32_t)c);
			if (fabsf(c) < 0x1p63f) add((uint64_t)(int64_t)c);
			if (a >= 0 && a < 0x1p32) add((uint32_t)a);
			if (a >= 0 && a < 0x1p64) add((uint64_t)a);
			add_double(sqrt(fabs(a))), add_double(floor(a)), add_double(trunc(b));
		}
		printf("%016llx\n", (unsigned long long)digest);
	}
	return 0;
}
