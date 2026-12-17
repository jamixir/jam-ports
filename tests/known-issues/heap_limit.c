// With JAM_HEAP malloc fails. Without it, CoreVM ends the program.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void) {
	static char *blocks[100];
	int n = 0;
	while (n < 100 && (blocks[n] = malloc(1 << 20))) memset(blocks[n++], 1, 1 << 20);
	printf("malloc fails %d, after %d MB\n", n < 100 && errno == ENOMEM, n);
	for (int i = 0; i < n; i++) free(blocks[i]);
	printf("and works again %d\n", malloc(3 << 20) != NULL);
}
