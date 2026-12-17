#include <unistd.h>
#include <stdio.h>
static char block[8 << 20];
int main(void) {
	write(1, block, sizeof block);
	fprintf(stderr, "written\n");
	return 0;
}
