// A picture that covers the window, and then a screenshot: SDL_RenderReadPixels must give the picture
#include <SDL.h>
#include <stdio.h>
int main(int argc, char **argv) {
	static Uint32 blue[64 * 64], shot[64 * 64];
	for (int i = 0; i < 64 * 64; i++) blue[i] = 0xff0000ff;
	SDL_Init(SDL_INIT_VIDEO);
	SDL_Window *w = SDL_CreateWindow("", 0, 0, 64, 64, 0);
	SDL_Renderer *r = SDL_CreateRenderer(w, -1, 0);
	SDL_Texture *t = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, 64, 64);
	SDL_UpdateTexture(t, NULL, blue, 64 * 4);
	SDL_SetRenderDrawColor(r, 255, 0, 0, 255), SDL_RenderClear(r);
	SDL_RenderCopy(r, t, NULL, NULL);
	int e = SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, shot, 64 * 4);
	printf("whole window: %d %08x, it must be %08x\n", e, shot[0], 0xff0000ff);
	SDL_RenderPresent(r);
	// The same with a rectangle that is not the whole window
	SDL_RenderClear(r);
	SDL_RenderCopy(r, t, NULL, &(SDL_Rect){0, 0, 63, 64});
	e = SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, shot, 64 * 4);
	printf("part of it:   %d %08x, it must be %08x\n", e, shot[0], 0xff0000ff);
	return 0;
}
