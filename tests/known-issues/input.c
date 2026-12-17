#include <stdio.h>
int main(void) {
	int a = getchar();
	return a == 255 && getchar() == '\n' && getchar() == 'x' ? 0 : 1;
}
