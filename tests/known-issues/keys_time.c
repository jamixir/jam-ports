// A hold time that is not a time must not upset the keys after it.
#include <jam.h>
#include <stdio.h>
#include <unistd.h>

int main(void) {
	struct jam_key key;
	for (int i = 0; i < 400; i++, usleep(10000))
		while (jam_key_next(&key)) printf("%s %s\n", key.name, key.down ? "down" : "up");
	return 0;
}
