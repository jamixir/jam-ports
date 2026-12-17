// Exceed the adaptive palette, switch to indexed and back, then reopen with
// a different size and rate. Exit with a kept frame still awaiting refresh.
#include "jam.h"
#define W 32
#define H 32
static uint32_t rgb[W * H], palette[256] = {0x00ff00};
static uint8_t indices[W * H];

int main(void) {
	const struct jam_picture color = {rgb, W * 4, W, H, JAM_RGB888, 0};
	const struct jam_picture indexed = {indices, W, W, H, JAM_INDEXED8, palette};
	jam_video_open(W, H, 10);
	for (int i = 0; i < W * H; i++) rgb[i] = i;
	jam_video_show(&color);
	jam_clock_sleep(50000000);
	jam_video_show(&indexed);
	jam_clock_sleep(100000000);
	for (int i = 0; i < W * H; i++) rgb[i] = 0xff0000;
	jam_video_show(&color);
	jam_clock_sleep(100000000);
	jam_video_open(17, 15, 5);
	jam_video_show(&color);
	jam_clock_sleep(50000000);
	for (int i = 0; i < W * H; i++) rgb[i] = 0x0000ff;
	jam_video_show(&color);
	jam_video_keep();
}
