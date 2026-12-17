// The PVM has no floating point: the compiler calls these functions for every operation.
// They replace those of compiler-rt, which spend most of their gas on branches. Here the common
// case, normal numbers in and out, is one straight line; everything else takes the slow path.
// Numbers are rounded to nearest, ties to even, as IEEE 754 asks. tests/float.c compares them
// with a real floating-point unit.
#include <stdbool.h>
#include <stdint.h>

typedef uint64_t u64;
typedef int64_t s64;
typedef unsigned __int128 u128;

#ifndef TEST
// Floating-point numbers travel in integer registers, so here they are integers from the start.
// Only the low half of a register with a float means something.
typedef u64 f64;
typedef u64 f32;
#define NAME(name) __##name
#define TAIL_CALL __attribute__((musttail))  // keeps the fast path from saving the return address
#endif

#define INLINE static inline __attribute__((always_inline))
#define SLOW static __attribute__((noinline))
#define TOP (1ull << 63)

// A format is given by its number of mantissa bits: 52 for double, 23 for float.
// Single-precision numbers are handled as 64-bit integers too.
#define DOUBLE 52
#define SINGLE 23

INLINE int exponent_max(int bits) { return bits == DOUBLE ? 0x7ff : 0xff; }
INLINE int bias(int bits) { return exponent_max(bits) >> 1; }
INLINE int width(int bits) { return bits == DOUBLE ? 64 : 32; }
INLINE u64 sign_bit(int bits) { return 1ull << (width(bits) - 1); }
INLINE u64 infinity(int bits) { return (u64)exponent_max(bits) << bits; }
INLINE u64 quiet_nan(int bits) { return infinity(bits) | 1ull << (bits - 1); }
INLINE s64 exponent(u64 a, int bits) { return a >> bits & exponent_max(bits); }
INLINE u64 magnitude(u64 a, int bits) { return a & (sign_bit(bits) - 1); }
// The mantissa with its leading one in the top bit
INLINE u64 mantissa(u64 a, int bits) { return a << (63 - bits) | TOP; }

// Keeps the compiler from turning one condition into several branches
INLINE int once(int condition) {
	__asm__("" : "+r"(condition));
	return condition;
}
INLINE int is_nan(u64 a, int bits) { return magnitude(a, bits) > infinity(bits); }

#ifdef TEST
INLINE u64 from_double(double a) { union { double f; u64 i; } u = {a}; return u.i; }
INLINE double to_double(u64 a) { union { u64 i; double f; } u = {a}; return u.f; }
INLINE u64 from_float(float a) { union { float f; uint32_t i; } u = {a}; return u.i; }
INLINE float to_float(u64 a) { union { uint32_t i; float f; } u = {a}; return u.f; }
#else
INLINE u64 from_double(f64 a) { return a; }
INLINE f64 to_double(u64 a) { return a; }
INLINE u64 from_float(f32 a) { return a; }
INLINE f32 to_float(u64 a) { return a; }
#endif

// Drops the low bits of a mantissa, to nearest; of two equally near numbers, the even one
INLINE u64 round_off(u64 m, int drop) {
	u64 kept = m >> drop, dropped = m << (64 - drop);
	return kept + ((dropped | (kept & 1)) > TOP);
}

// The mantissa has its leading one in the top bit, and any bit that was lost in its lowest.
// Rounding up to the next power of two, even to infinity, carries into the exponent by itself.
INLINE u64 pack(u64 sign, s64 e, u64 m, int bits) {
	return (sign | (u64)(e - 1) << bits) + round_off(m, 63 - bits);
}

INLINE int is_normal(s64 e, int bits) { return (u64)(e - 1) < (u64)exponent_max(bits) - 1; }

// --- The slow path: zeros, infinities, not-a-numbers, and numbers too small to be normal

struct parts {
	u64 sign, m;
	s64 e;
	enum { ZERO, FINITE, INFINITE, NOT_A_NUMBER } kind;
};

INLINE struct parts unpack(u64 a, int bits) {
	struct parts p = {a & sign_bit(bits), mantissa(a, bits), exponent(a, bits), FINITE};
	u64 fraction = a & ((1ull << bits) - 1);
	if (p.e == exponent_max(bits)) p.kind = fraction ? NOT_A_NUMBER : INFINITE;
	else if (p.e == 0) {
		if (!fraction) p.kind = ZERO;
		else {
			int shift = __builtin_clzll(fraction);
			p.m = fraction << shift;
			p.e = 1 - (shift - (63 - bits));
		}
	}
	return p;
}

INLINE u64 shift_right_sticky(u64 m, s64 by) {
	if (by > 63) return m != 0;
	return by ? m >> by | (m << (64 - by) != 0) : m;
}

INLINE u64 pack_any(u64 sign, s64 e, u64 m, int bits) {
	if (e >= exponent_max(bits)) return sign | infinity(bits);
	if (e >= 1) return pack(sign, e, m, bits);
	// Too small to have a leading one
	return sign | round_off(shift_right_sticky(m, 1 - e), 63 - bits);
}

INLINE u64 multiply_slow(u64 a, u64 b, int bits) {
	bool by_zero = !magnitude(a, bits) || !magnitude(b, bits);
	if (by_zero && magnitude(a, bits) < infinity(bits) && magnitude(b, bits) < infinity(bits))
		return (a ^ b) & sign_bit(bits);
	struct parts x = unpack(a, bits), y = unpack(b, bits);
	u64 sign = x.sign ^ y.sign;
	if (x.kind == NOT_A_NUMBER || y.kind == NOT_A_NUMBER) return quiet_nan(bits);
	if (x.kind == INFINITE || y.kind == INFINITE)
		return x.kind == ZERO || y.kind == ZERO ? quiet_nan(bits) : sign | infinity(bits);
	u128 product = (u128)x.m * y.m;
	int shift = !(product >> 127);
	product <<= shift;
	return pack_any(sign, x.e + y.e - bias(bits) + 1 - shift, product >> 64 | ((u64)product != 0), bits);
}

INLINE u64 add_slow(u64 a, u64 b, int bits) {
	struct parts x = unpack(a, bits), y = unpack(b, bits);
	if (x.kind == NOT_A_NUMBER || y.kind == NOT_A_NUMBER) return quiet_nan(bits);
	if (x.kind == INFINITE) return y.kind == INFINITE && x.sign != y.sign ? quiet_nan(bits) : a;
	if (y.kind == INFINITE) return b;
	if (x.kind == ZERO && y.kind == ZERO) return a & b;
	if (x.kind == ZERO) return b;
	if (y.kind == ZERO) return a;
	if (x.e < y.e || (x.e == y.e && x.m < y.m)) {
		struct parts swap = x;
		x = y, y = swap;
	}
	u64 m = x.m >> 1, n = shift_right_sticky(y.m >> 1, x.e - y.e);
	m = x.sign == y.sign ? m + n : m - n;
	if (!m) return 0;
	int shift = __builtin_clzll(m);
	return pack_any(x.sign, x.e + 1 - shift, m << shift, bits);
}

SLOW f64 multiply_slow_double(f64 a, f64 b) { return to_double(multiply_slow(from_double(a), from_double(b), DOUBLE)); }
SLOW f32 multiply_slow_single(f32 a, f32 b) { return to_float(multiply_slow(from_float(a), from_float(b), SINGLE)); }
SLOW f64 add_slow_double(f64 a, f64 b) { return to_double(add_slow(from_double(a), from_double(b), DOUBLE)); }
SLOW f32 add_slow_single(f32 a, f32 b) { return to_float(add_slow(from_float(a), from_float(b), SINGLE)); }

// --- Multiplication

f64 NAME(muldf3)(f64 fa, f64 fb) {
	u64 a = from_double(fa), b = from_double(fb);
	u128 product = (u128)mantissa(a, DOUBLE) * mantissa(b, DOUBLE);
	u64 high = product >> 64, two = high >> 63;
	s64 ea = exponent(a, DOUBLE), eb = exponent(b, DOUBLE), e = ea + eb - bias(DOUBLE) + two;
	if (!once(is_normal(ea, DOUBLE) & is_normal(eb, DOUBLE) & is_normal(e, DOUBLE)))
		TAIL_CALL return multiply_slow_double(fa, fb);
	u64 m = high << (two ^ 1) | ((u64)product != 0);
	return to_double(pack((a ^ b) & sign_bit(DOUBLE), e, m, DOUBLE));
}

f32 NAME(mulsf3)(f32 fa, f32 fb) {
	u64 a = from_float(fa), b = from_float(fb);
	// The product of two 24-bit mantissas is exact
	u64 high = (u128)mantissa(a, SINGLE) * mantissa(b, SINGLE) >> 64, two = high >> 63;
	s64 ea = exponent(a, SINGLE), eb = exponent(b, SINGLE), e = ea + eb - bias(SINGLE) + two;
	if (!once(is_normal(ea, SINGLE) & is_normal(eb, SINGLE) & is_normal(e, SINGLE)))
		TAIL_CALL return multiply_slow_single(fa, fb);
	return to_float(pack((a ^ b) & sign_bit(SINGLE), e, high << (two ^ 1), SINGLE));
}

// --- Addition

struct sum {
	u64 sign, m;
	s64 e;
	int ok;
};

INLINE struct sum add(u64 a, u64 b, int bits) {
	int unused = 64 - width(bits);
	u64 x = a << (unused + 1) < b << (unused + 1) ? b : a, y = a ^ b ^ x;  // x is the larger one
	s64 ex = exponent(x, bits), ey = exponent(y, bits);
	u64 has_one = ey != 0;  // zero and numbers too small to be normal have no leading one
	u64 by = ex - ey - (has_one ^ 1);
	by = by < 63 ? by : 63;
	// One bit of room at the top for the sum; far more at the bottom than rounding needs
	u64 n = (y << (64 - bits) >> 2) | has_one << 62, shifted = n >> by;
	n = shifted | (shifted << by != n);
	u64 subtract = (s64)((x ^ y) << unused) >> 63;
	u64 m = (mantissa(x, bits) >> 1) + (n ^ subtract) - subtract;
	int shift = __builtin_clzll(m | 1);
	s64 e = ex + 1 - shift;
	return (struct sum){x & sign_bit(bits), m << shift, e, once(is_normal(ex, bits) & is_normal(e, bits) & (m != 0))};
}

f64 NAME(adddf3)(f64 a, f64 b) {
	struct sum sum = add(from_double(a), from_double(b), DOUBLE);
	if (!sum.ok) TAIL_CALL return add_slow_double(a, b);
	return to_double(pack(sum.sign, sum.e, sum.m, DOUBLE));
}

f32 NAME(addsf3)(f32 a, f32 b) {
	struct sum sum = add(from_float(a), from_float(b), SINGLE);
	if (!sum.ok) TAIL_CALL return add_slow_single(a, b);
	return to_float(pack(sum.sign, sum.e, sum.m, SINGLE));
}

f64 NAME(subdf3)(f64 a, f64 b) {
	f64 minus_b = to_double(from_double(b) ^ sign_bit(DOUBLE));
	struct sum sum = add(from_double(a), from_double(minus_b), DOUBLE);
	if (!sum.ok) TAIL_CALL return add_slow_double(a, minus_b);
	return to_double(pack(sum.sign, sum.e, sum.m, DOUBLE));
}

f32 NAME(subsf3)(f32 a, f32 b) {
	f32 minus_b = to_float(from_float(b) ^ sign_bit(SINGLE));
	struct sum sum = add(from_float(a), from_float(minus_b), SINGLE);
	if (!sum.ok) TAIL_CALL return add_slow_single(a, minus_b);
	return to_float(pack(sum.sign, sum.e, sum.m, SINGLE));
}

// --- Comparison: negative, zero or positive; "unordered" if one is not a number

// The same order as the numbers, with both zeros equal
INLINE s64 order(u64 a, int bits) {
	s64 m = magnitude(a, bits);
	return a & sign_bit(bits) ? -m : m;
}

INLINE int compare(u64 a, u64 b, int bits, int unordered) {
	s64 x = order(a, bits), y = order(b, bits);
	int result = (x > y) - (x < y);
	return is_nan(a, bits) | is_nan(b, bits) ? unordered : result;
}

#define COMPARE(name, unordered) \
	int NAME(name##df2)(f64 a, f64 b) { return compare(from_double(a), from_double(b), DOUBLE, unordered); } \
	int NAME(name##sf2)(f32 a, f32 b) { return compare(from_float(a), from_float(b), SINGLE, unordered); }

COMPARE(lt, 1)
COMPARE(le, 1)
COMPARE(eq, 1)
COMPARE(ne, 1)
COMPARE(gt, -1)
COMPARE(ge, -1)

int NAME(unorddf2)(f64 a, f64 b) { return is_nan(from_double(a), DOUBLE) | is_nan(from_double(b), DOUBLE); }
int NAME(unordsf2)(f32 a, f32 b) { return is_nan(from_float(a), SINGLE) | is_nan(from_float(b), SINGLE); }

// --- From and to integers

INLINE u64 from_integer(u64 n, bool negative, int bits) {
	u64 m = negative ? -n : n;
	int shift = __builtin_clzll(m | 1);
	u64 result = pack(negative ? sign_bit(bits) : 0, bias(bits) + 63 - shift, m << shift, bits);
	return m ? result : 0;
}

f64 NAME(floatsidf)(int32_t n) { return to_double(from_integer((s64)n, n < 0, DOUBLE)); }
f64 NAME(floatdidf)(int64_t n) { return to_double(from_integer(n, n < 0, DOUBLE)); }
f64 NAME(floatunsidf)(uint32_t n) { return to_double(from_integer(n, false, DOUBLE)); }
f64 NAME(floatundidf)(uint64_t n) { return to_double(from_integer(n, false, DOUBLE)); }
f32 NAME(floatsisf)(int32_t n) { return to_float(from_integer((s64)n, n < 0, SINGLE)); }
f32 NAME(floatdisf)(int64_t n) { return to_float(from_integer(n, n < 0, SINGLE)); }
f32 NAME(floatunsisf)(uint32_t n) { return to_float(from_integer(n, false, SINGLE)); }
f32 NAME(floatundisf)(uint64_t n) { return to_float(from_integer(n, false, SINGLE)); }

// Drops the fraction; what does not fit becomes the nearest limit
INLINE u64 to_integer(u64 a, int bits, int size, bool is_signed) {
	bool negative = a & sign_bit(bits);
	s64 e = exponent(a, bits) - bias(bits);
	u64 limit = is_signed ? (1ull << (size - 1)) - !negative : negative ? 0 : ~0ull >> (64 - size);
	u64 by = e < -1 ? 63 : 62 - e;  // the leading one goes from bit 62 to bit e
	u64 n = (mantissa(a, bits) >> 1) >> (by & 63);
	if (size == 64) n = e == 63 ? mantissa(a, bits) : n;
	n = e >= size ? ~0ull : n;
	n = n < limit ? n : limit;
	return negative ? -n : n;
}

int32_t NAME(fixdfsi)(f64 a) { return to_integer(from_double(a), DOUBLE, 32, true); }
int64_t NAME(fixdfdi)(f64 a) { return to_integer(from_double(a), DOUBLE, 64, true); }
uint32_t NAME(fixunsdfsi)(f64 a) { return to_integer(from_double(a), DOUBLE, 32, false); }
uint64_t NAME(fixunsdfdi)(f64 a) { return to_integer(from_double(a), DOUBLE, 64, false); }
int32_t NAME(fixsfsi)(f32 a) { return to_integer(from_float(a), SINGLE, 32, true); }
int64_t NAME(fixsfdi)(f32 a) { return to_integer(from_float(a), SINGLE, 64, true); }
uint32_t NAME(fixunssfsi)(f32 a) { return to_integer(from_float(a), SINGLE, 32, false); }
uint64_t NAME(fixunssfdi)(f32 a) { return to_integer(from_float(a), SINGLE, 64, false); }

// --- Between float and double

INLINE u64 convert(u64 a, int from, int to) {
	struct parts p = unpack(a, from);
	u64 sign = p.sign ? sign_bit(to) : 0;
	if (p.kind == NOT_A_NUMBER) return sign | quiet_nan(to);
	if (p.kind == INFINITE) return sign | infinity(to);
	if (p.kind == ZERO) return sign;
	return pack_any(sign, p.e - bias(from) + bias(to), p.m, to);
}

SLOW f64 extend_slow(f32 a) { return to_double(convert(from_float(a), SINGLE, DOUBLE)); }
SLOW f32 truncate_slow(f64 a) { return to_float(convert(from_double(a), DOUBLE, SINGLE)); }

f64 NAME(extendsfdf2)(f32 fa) {
	u64 a = from_float(fa), m = magnitude(a, SINGLE);
	if (!once(is_normal(exponent(a, SINGLE), SINGLE) | (m == 0))) TAIL_CALL return extend_slow(fa);
	u64 result = (m << (DOUBLE - SINGLE)) + ((u64)(bias(DOUBLE) - bias(SINGLE)) << DOUBLE);
	return to_double(a >> 31 << 63 | (m ? result : 0));
}

f32 NAME(truncdfsf2)(f64 fa) {
	u64 a = from_double(fa);
	s64 e = exponent(a, DOUBLE) - bias(DOUBLE) + bias(SINGLE);
	if (!once(is_normal(e, SINGLE) | (magnitude(a, DOUBLE) == 0))) TAIL_CALL return truncate_slow(fa);
	u64 result = pack(0, e, mantissa(a, DOUBLE), SINGLE);
	return to_float(a >> 63 << 31 | (magnitude(a, DOUBLE) ? result : 0));
}
