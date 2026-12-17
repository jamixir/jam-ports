// 5 seconds of picture. The sound is opened after START seconds and is a loud tone from its first sample;
// the picture turns white at the same moment.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "jam.h"
#define W 64
#define H 48
static uint8_t pixels[W * H];
static uint32_t colors[256] = {0, 0xffffff};
int main(int argc, char **argv) {
	double start = argc > 1 ? atof(argv[1]) : 2;
	int again = argc > 2 ? atoi(argv[2]) : 0;   // opens the sound a second time, 1 s later
	const struct jam_picture p = {pixels, W, W, H, JAM_INDEXED8, colors};
	jam_video_open(W, H, 30);
	jam_video_show(&p);
	uint64_t begin = jam_clock_ns();
	static int16_t tone[800];
	for (int i = 0; i < 800; i++) tone[i] = i % 20 < 10 ? 12000 : -12000;
	int opened = 0;
	while (jam_clock_ns() - begin < 5000000000ull) {
		double t = (jam_clock_ns() - begin) / 1e9;
		if (t >= start && !opened) { jam_audio_open(8000, 1); memset(pixels, 1, sizeof pixels); opened = 1; }
		if (again && opened == 1 && t >= start + 1) { jam_audio_open(8000, 1); opened = 2; }
		jam_video_show(&p);
		if (opened) jam_audio_play(tone, 800), jam_audio_wait();   // a tenth of a second
		else jam_clock_sleep(100000000);
	}
	return 0;
}
