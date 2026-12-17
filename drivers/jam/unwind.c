// Rust's standard library asks for the calls that led to a panic. There are no tables to find them with:
// the message of the panic has its file and line, and jam-run --profile shows the calls.
#define NOTHING(name, ...) __attribute__((weak)) unsigned long name(__VA_ARGS__) { return 0; }

__attribute__((weak)) int _Unwind_Backtrace(void *each, void *data) {
	return 5;  // _URC_END_OF_STACK
}
// Only called for a frame that _Unwind_Backtrace found
NOTHING(_Unwind_GetIP, void *frame)
NOTHING(_Unwind_GetIPInfo, void *frame, int *before)
NOTHING(_Unwind_GetCFA, void *frame)
NOTHING(_Unwind_GetGR, void *frame, int number)
NOTHING(_Unwind_FindEnclosingFunction, void *place)
