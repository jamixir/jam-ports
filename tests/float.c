// Compares drivers/jam/float.c with the floating-point unit of this machine:
//   cc -O2 -fno-builtin -o float tests/float.c && ./float
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST
#define NAME(name) jam_##name
#define TAIL_CALL
typedef double f64;
typedef float f32;
#include "../drivers/jam/float.c"

static u64 state = 88172645463325252ull;
static u64 next(void) { return state ^= state << 13, state ^= state >> 7, state ^= state << 17; }

// Random bits, but often with the exponents and mantissas where mistakes hide
static u64 pick(int bits) {
	u64 a = next(), choice = next(), max = exponent_max(bits);
	u64 e = a >> bits & max, m = a & ((1ull << bits) - 1);
	switch (choice & 7) {
	case 0: e = 0; break;
	case 1: e = max - (choice >> 3 & 1); break;
	case 2: case 3: e = bias(bits) + (choice >> 3 & 63) - 32; break;
	case 4: e = choice >> 3 & 63; break;
	}
	switch (choice >> 16 & 7) {
	case 0: m = 0; break;
	case 1: m = (1ull << bits) - 1; break;
	case 2: m &= ~0ull << (choice >> 24) % bits; break;
	case 3: m >>= (choice >> 24) % bits; break;
	}
	return (choice >> 32 & 1) << (width(bits) - 1) | e << bits | m;
}

static long failures;
static void check(const char *name, u64 a, u64 b, u64 got, u64 expected) {
	if (got == expected) return;
	if (failures++ < 20) printf("%s(%016llx, %016llx) = %016llx, not %016llx\n", name, a, b, got, expected);
}
static u64 same_nan(u64 a, int bits) { return magnitude(a, bits) > infinity(bits) ? quiet_nan(bits) : a; }
#define D(x) same_nan(from_double(x), DOUBLE)
#define F(x) same_nan(from_float(x), SINGLE)
static int sign_of(int x) { return (x > 0) - (x < 0); }

int main(int argc, char **argv) {
	long count = argc > 1 ? atol(argv[1]) : 100000000;
	for (long i = 0; i < count; i++) {
		u64 ia = pick(DOUBLE), ib = i % 5 ? pick(DOUBLE) : ia ^ (next() & (1ull << 63 | 7)), ic = pick(SINGLE);
		u64 id = i % 5 ? pick(SINGLE) : ic ^ (next() & (1ull << 31 | 7));
		double a = to_double(ia), b = to_double(ib);
		float c = to_float(ic), d = to_float(id);
		check("muldf3", ia, ib, D(jam_muldf3(a, b)), D(a * b));
		check("adddf3", ia, ib, D(jam_adddf3(a, b)), D(a + b));
		check("subdf3", ia, ib, D(jam_subdf3(a, b)), D(a - b));
		check("mulsf3", ic, id, F(jam_mulsf3(c, d)), F(c * d));
		check("addsf3", ic, id, F(jam_addsf3(c, d)), F(c + d));
		check("subsf3", ic, id, F(jam_subsf3(c, d)), F(c - d));
		check("ltdf2", ia, ib, jam_ltdf2(a, b) < 0, a < b);
		check("ledf2", ia, ib, jam_ledf2(a, b) <= 0, a <= b);
		check("gtdf2", ia, ib, jam_gtdf2(a, b) > 0, a > b);
		check("gedf2", ia, ib, jam_gedf2(a, b) >= 0, a >= b);
		check("eqdf2", ia, ib, jam_eqdf2(a, b) == 0, a == b);
		check("nedf2", ia, ib, jam_nedf2(a, b) != 0, a != b);
		check("unorddf2", ia, ib, jam_unorddf2(a, b) != 0, isunordered(a, b));
		check("ltsf2", ic, id, jam_ltsf2(c, d) < 0, c < d);
		check("lesf2", ic, id, jam_lesf2(c, d) <= 0, c <= d);
		check("gtsf2", ic, id, jam_gtsf2(c, d) > 0, c > d);
		check("gesf2", ic, id, jam_gesf2(c, d) >= 0, c >= d);
		check("eqsf2", ic, id, jam_eqsf2(c, d) == 0, c == d);
		check("unordsf2", ic, id, jam_unordsf2(c, d) != 0, isunordered(c, d));
		check("extendsfdf2", ic, 0, D(jam_extendsfdf2(c)), D((double)c));
		check("truncdfsf2", ia, 0, F(jam_truncdfsf2(a)), F((float)a));
		u64 n = next() >> (next() & 63);
		if (next() & 1) n = -n;
		check("floatsidf", n, 0, D(jam_floatsidf(n)), D((double)(int32_t)n));
		check("floatdidf", n, 0, D(jam_floatdidf(n)), D((double)(int64_t)n));
		check("floatunsidf", n, 0, D(jam_floatunsidf(n)), D((double)(uint32_t)n));
		check("floatundidf", n, 0, D(jam_floatundidf(n)), D((double)n));
		check("floatsisf", n, 0, F(jam_floatsisf(n)), F((float)(int32_t)n));
		check("floatdisf", n, 0, F(jam_floatdisf(n)), F((float)(int64_t)n));
		check("floatunsisf", n, 0, F(jam_floatunsisf(n)), F((float)(uint32_t)n));
		check("floatundisf", n, 0, F(jam_floatundisf(n)), F((float)n));
		// Only where C says what the result is
		if (a > -2147483649.0 && a < 2147483648.0) check("fixdfsi", ia, 0, jam_fixdfsi(a), (int32_t)a);
		if (a >= -0x1p63 && a < 0x1p63) check("fixdfdi", ia, 0, jam_fixdfdi(a), (int64_t)a);
		if (a > -1 && a < 4294967296.0) check("fixunsdfsi", ia, 0, jam_fixunsdfsi(a), (uint32_t)a);
		if (a > -1 && a < 0x1p64) check("fixunsdfdi", ia, 0, jam_fixunsdfdi(a), (uint64_t)a);
		if (c >= -0x1p31f && c < 0x1p31f) check("fixsfsi", ic, 0, jam_fixsfsi(c), (int32_t)c);
		if (c >= -0x1p63f && c < 0x1p63f) check("fixsfdi", ic, 0, jam_fixsfdi(c), (int64_t)c);
		if (c > -1 && c < 0x1p32f) check("fixunssfsi", ic, 0, jam_fixunssfsi(c), (uint32_t)c);
		if (c > -1 && c < 0x1p64f) check("fixunssfdi", ic, 0, jam_fixunssfdi(c), (uint64_t)c);
	}
	printf("%ld rounds, %ld failures\n", count, failures);
	return failures != 0;
}
