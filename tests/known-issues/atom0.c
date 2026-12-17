#include <stdio.h>
#include <stdatomic.h>
int main(int argc, char **argv) {
	if (argc > 3) atomic_fetch_add((_Atomic int *)0, 1);
	if (argc > 4) return atomic_load((_Atomic int *)0);
	if (argc > 5) { int e = 0; atomic_compare_exchange_strong((_Atomic int *)0, &e, 3); }
	puts("ok"); return 0; }
