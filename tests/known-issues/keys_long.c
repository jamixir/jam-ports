// Prints the keys that come in argv[1] seconds
#include <stdio.h>
#include <stdlib.h>
#include "jam.h"
int main(int argc, char **argv) {
	struct jam_key key;
	int events = 0;
	while (jam_clock_ns() < atof(argv[1]) * 1e9) {
		while (jam_key_next(&key)) {
			events++;
			if (events <= 12) printf("%.2f %s %s\n", jam_clock_ns() / 1e9, key.name, key.down ? "down" : "up");
		}
		jam_clock_sleep(10000000);
	}
	printf("%d events\n", events);
	return 0;
}
