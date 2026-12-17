// A scene, and over the whole window a layer that multiplies or adds to it. What goes out?
#include <SDL.h>
#include <stdio.h>
static Uint32 scene[64 * 64], layer[64 * 64];
int main(int argc, char **argv) {
	SDL_BlendMode mode = *argv[1] == 'a' ? SDL_BLENDMODE_ADD : SDL_BLENDMODE_MOD;
	for (int i = 0; i < 64 * 64; i++) scene[i] = i % 64 < 32 ? 0xff0000 : 0x00ff00, layer[i] = mode == SDL_BLENDMODE_ADD ? 0x0000ff : 0xffffff;
	SDL_Init(SDL_INIT_VIDEO);
	SDL_Window *w = SDL_CreateWindow("", 0, 0, 64, 64, 0);
	SDL_Renderer *r = SDL_CreateRenderer(w, -1, 0);
	SDL_Texture *a = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, 64, 64);
	SDL_Texture *b = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGB888, SDL_TEXTUREACCESS_STATIC, 64, 64);
	SDL_UpdateTexture(a, NULL, scene, 64 * 4), SDL_UpdateTexture(b, NULL, layer, 64 * 4);
	SDL_SetTextureBlendMode(b, mode);
	for (int i = 0; i < 10; i++) {
		SDL_RenderClear(r);
		SDL_RenderCopy(r, a, NULL, NULL);
		SDL_RenderCopy(r, b, NULL, *argv[2] == 'w' ? NULL : &(SDL_Rect){0, 0, 64, 63});
		SDL_RenderPresent(r);
	}
	return 0;
}
