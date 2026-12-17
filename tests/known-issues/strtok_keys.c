// A program that looks at the keys while it goes over a list with strtok
#include <stdio.h>
#include <string.h>
#include "jam.h"
int main(void) {
	char list[] = "one,two,three,four";
	struct jam_key key;
	int keys = 0;
	for (char *word = strtok(list, ","); word; word = strtok(NULL, ",")) {
		printf("%s\n", word);
		while (jam_key_next(&key)) keys++;
		jam_clock_sleep(20000000);
	}
	printf("%d key events\n", keys);
	return 0;
}
