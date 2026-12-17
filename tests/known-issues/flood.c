#include <unistd.h>
#include <stdio.h>
static char block[1 << 20];
int main(void) {
	for (int i = 0; i < 40; i++) write(1, block, sizeof block);   // 40 MB of output, almost no gas
	fprintf(stderr, "all written\n");
	return 0;
}
