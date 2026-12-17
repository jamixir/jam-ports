#include "internal.h"
#include "jam.h"

#define MICROSECOND 1000u
#define MILLISECOND 1000000u
#define FREE_READS 64  // a program may look at the clock this often before it counts as waiting

void (*jam_clock_moved)(uint64_t now);

static uint64_t now;
static uint64_t step = MICROSECOND;
static unsigned reads;

uint64_t jam_clock_now(void) {
	return now;
}

void jam_clock_move(uint64_t ns) {
	now += ns;
	if (jam_clock_moved) jam_clock_moved(now);
}

uint64_t jam_clock_ns(void) {
	if (++reads <= FREE_READS) {
		jam_clock_move(MICROSECOND);
	} else {
		jam_thread_sleep(step);
		if (step < MILLISECOND) step *= 2;
	}
	return now;
}

long jam_sleep(uint64_t ns) {
	step = MICROSECOND;
	reads = 0;
	return jam_thread_sleep(ns);
}

void jam_clock_sleep(uint64_t ns) {
	jam_sleep(ns);
}
