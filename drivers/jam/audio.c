#include "corevm_guest.h"
#include "jam.h"

#define SECOND 1000000000ull

static int rate, channels;
static uint64_t played, opened_at;

void jam_audio_open(int sample_rate, int channel_count) {
	rate = sample_rate, channels = channel_count;
	played = 0;
	opened_at = jam_clock_ns();
	corevm_audio_mode(&(struct CoreVmAudioMode){
		.sample_rate = rate, .channels = channels, .sample_format = COREVM_AUDIO_S16LE});
}

void jam_audio_play(const int16_t *samples, size_t frames) {
	played += frames;
	corevm_yield_audio_samples(samples, frames * channels * sizeof *samples);
}

void jam_audio_wait(void) {
	uint64_t end = opened_at + played * SECOND / rate, now = jam_clock_ns();
	if (end > now) jam_clock_sleep(end - now);
}
