// CoreVM ends a program that has used more than 11.8 MB, without a warning. With JAM_HEAP=BYTES, malloc
// never uses more than this, and the program is told that there is no more memory.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// malloc's memory starts at one place and grows until this size
bool jam_heap_until(uint64_t size) {
	static uint64_t limit;
	if (!limit) {
		const char *setting = getenv("JAM_HEAP");
		limit = setting ? strtoull(setting, NULL, 0) : 0;
		if (!limit) limit = UINT64_MAX;
	}
	return size <= limit;
}
