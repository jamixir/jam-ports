// SDL_OpenAudio must honor the same JAM_AUDIO cap as SDL_OpenAudioDevice.
#include <SDL.h>
#include <stdio.h>

static void silence(void *unused, Uint8 *samples, int size) {
	SDL_memset(samples, 0, size);
}

int main(void) {
	SDL_AudioSpec want = {.freq = 48000, .format = AUDIO_S16SYS, .channels = 2, .samples = 256, .callback = silence};
	if (SDL_Init(SDL_INIT_AUDIO) != 0 || SDL_OpenAudio(&want, NULL) != 0) {
		puts(SDL_GetError());
		return 1;
	}
	SDL_PauseAudio(0);
	SDL_Delay(100);
	SDL_CloseAudio();
	return 0;
}
