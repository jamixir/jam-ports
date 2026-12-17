// Every picture that is shown is one color. While the next one is being drawn, time passes: argv[1] ms.
// Nothing that was not shown may go out: a picture with two colors is a half-drawn one.
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
int main(int argc, char **argv) {
	int ms = atoi(argv[1]);
	SDL_Init(SDL_INIT_VIDEO);
	SDL_Window *w = SDL_CreateWindow("", 0, 0, 64, 64, 0);
	SDL_Surface *s = SDL_GetWindowSurface(w);
	for (int i = 0; i < 60; i++) {
		Uint32 color = i % 2 ? 0xff0000 : 0x0000ff;
		SDL_FillRect(s, &(SDL_Rect){0, 0, 32, 64}, color);
		if (i) SDL_Delay(ms);  // the second half takes a while to draw
		SDL_FillRect(s, &(SDL_Rect){32, 0, 32, 64}, color);
		SDL_UpdateWindowSurface(w);
	}
	return 0;
}
