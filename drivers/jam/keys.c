#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "corevm_guest.h"
#include "jam.h"

#define SECOND 1000000000ull
#define TYPED_HOLD 0.1

// Events in the order they happen
struct event {
	struct event *next;
	uint64_t time;
	bool down;
	char name[24];
};

static struct event *events;

static void add(uint64_t time, const char *name, bool down) {
	struct event *event = calloc(1, sizeof *event), **place = &events;
	if (!event) return;
	event->time = time, event->down = down;
	strncpy(event->name, name, sizeof event->name - 1);
	while (*place && (*place)->time <= time) place = &(*place)->next;
	event->next = *place, *place = event;
}

static void press(uint64_t time, uint64_t hold, const char *name) {
	add(time, name, true);
	add(time + hold, name, false);
}

// A number from outside: NaN, negative and huge ones do not fit in the clock
static bool is_time(double seconds) { return seconds >= 0 && seconds < 1e6; }

static void read_script(void) {
	FILE *file = fopen("keys.txt", "r");
	char line[128], name[24];
	double at, hold;
	if (!file) return;
	while (fgets(line, sizeof line, file))
		if (sscanf(line, "%lf %lf %23[^\n]", &at, &hold, name) == 3 && is_time(at) && is_time(hold))
			press(at * SECOND, hold * SECOND, name);
	fclose(file);
}

// What is typed in the monitor is a list of keys, one after the other: "Up:2 a Left_Ctrl Return" holds
// Up for two seconds, then presses A, left Ctrl and Return. Other words are typed letter by letter.
static void read_console(void) {
	static uint64_t free_from;  // when the keys that were typed before are over
	static uint64_t next_look;
	char typed[256], name[24];
	if (jam_clock_ns() < next_look) return;  // each look costs 40000 gas, and programs look all the time
	next_look = jam_clock_ns() + SECOND / 60;
	size_t size = corevm_try_read_console_data_into(typed, sizeof typed - 1);
	if (size == (size_t)COREVM_NONE) return;
	if (size >= sizeof typed) {
		// The host leaves a message queued until the buffer is large enough.
		for (size_t room = 512; room <= UINT32_MAX; room *= 2) {
			char *skip = malloc(room);
			if (!skip) break;
			size_t got = corevm_try_read_console_data_into(skip, room);
			free(skip);
			if (got <= room || got == (size_t)COREVM_NONE) break;
		}
		return;
	}
	typed[size] = 0;
	if (free_from < jam_clock_ns()) free_from = jam_clock_ns();
	char *state;
	for (char *word = strtok_r(typed, " \r\n", &state); word; word = strtok_r(NULL, " \r\n", &state)) {
		double hold = TYPED_HOLD;
		bool is_name = word[0] >= 'A' && word[0] <= 'Z' && word[1];
		if (is_name) {
			sscanf(word, "%23[^:]:%lf", name, &hold);
			if (!is_time(hold)) hold = TYPED_HOLD;
			for (char *c = name; *c; c++) if (*c == '_') *c = ' ';
			press(free_from, hold * SECOND, name);
			free_from += (hold + TYPED_HOLD) * SECOND;
		} else {
			for (char *c = word; *c; c++, free_from += 2 * TYPED_HOLD * SECOND) press(free_from, TYPED_HOLD * SECOND, (char[]){*c, 0});
		}
	}
}

bool jam_key_next(struct jam_key *key) {
	static bool started;
	static struct event *last;
	if (!started) started = true, read_script();
	free(last), last = NULL;
	if (!events || events->time > jam_clock_ns()) {
		read_console();
		if (!events || events->time > jam_clock_ns()) return false;
	}
	last = events, events = events->next;
	key->name = last->name, key->down = last->down;
	return true;
}
