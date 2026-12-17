// The runner must reject a buffer larger than the entire address space before copying it.
#include <unistd.h>
int main(void) {
	volatile size_t size = 1ull << 62;
	return write(1, "x", size) < 0;
}
