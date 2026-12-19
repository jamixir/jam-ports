// Drivers for C programs that run on JAM, inside CoreVM.
//
// Time is virtual: it advances on reads, sleeps and screen refreshes.
// The same program with the same files always does exactly the same thing.
#ifndef JAM_H
#define JAM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// --- Clock
uint64_t jam_clock_ns(void);           // reading it moves it a little, so that waiting loops end
void jam_clock_sleep(uint64_t ns);

// --- Picture. The screen goes out FPS times per second, with the same picture if there is no new one.
// It has 8 bits per pixel and a palette, so at most 256 colors at a time; other formats are
// converted, exactly if the picture has few enough colors.
enum jam_format {
	JAM_INDEXED8,  // each pixel is the number of one of 256 colors. By far the cheapest one
	JAM_RGB555,
	JAM_RGB565,
	JAM_RGB888,    // 0x00RRGGBB
	JAM_BGR888,    // 0x00BBGGRR
};
struct jam_picture {
	const void *pixels;
	size_t pitch;       // bytes from one row to the next
	int width, height;  // sampled to the size of the screen if it is another
	enum jam_format format;
	const uint32_t *colors;  // of JAM_INDEXED8, 0x00RRGGBB
};
void jam_video_open(int width, int height, int fps);  // the environment can change it: JAM_VIDEO=160x144@30
// Sets what the screen shows from now on. Pixels and colors are read when a frame goes out, so
// they have to stay where they are until the next call, or until jam_video_keep.
void jam_video_show(const struct jam_picture *picture);
void jam_video_keep(void);             // copies the picture: its pixels are no longer needed
void jam_video_wait(void);             // until the next refresh of a 60 Hz screen, as vsync does
void jam_video_wait_frame(void);       // until the next frame goes out: a program that waits here draws no picture in vain

// --- Sound: 16-bit samples, interleaved
void jam_audio_open(int rate, int channels);
void jam_audio_play(const int16_t *samples, size_t frames);
void jam_audio_wait(void);             // until what was played is over

// --- Keys: from the file keys.txt ("seconds hold-seconds key") and typed in the console.
// Key names are those of SDL: A, 1, Return, Escape, Space, Left, Left Ctrl, F1...
struct jam_key {
	const char *name;
	bool down;
};
bool jam_key_next(struct jam_key *key);  // the next event the clock has reached, if any

#ifdef __cplusplus
}
#endif
#endif
