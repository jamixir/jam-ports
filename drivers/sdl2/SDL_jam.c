/* SDL2 on top of the JAM drivers: screen, sound, keys and paths.
   It is linked in the place of SDL's "dummy" drivers. */
#include "SDL_internal.h"

#include "SDL_audio.h"
#include "SDL_hints.h"
#include "audio/SDL_audio_c.h"
#include "audio/SDL_sysaudio.h"
#include "events/SDL_events_c.h"
#include "render/SDL_sysrender.h"
#include "video/SDL_pixels_c.h"
#include "video/SDL_sysvideo.h"

#include "jam.h"
#include "samplerate.h"

#define SCREEN_FORMAT SDL_PIXELFORMAT_RGB888
#define SURFACE "jam_surface"
#define MAX_RATE 24000

static int max_rate(void)
{
    const char *setting = SDL_getenv("JAM_AUDIO");
    int rate = setting ? SDL_atoi(setting) : MAX_RATE;
    return rate > 0 ? rate : MAX_RATE;
}

/* --- Sound */

static int JAM_OpenAudio(SDL_AudioDevice *_this, const char *name)
{
    /* The legacy SDL_OpenAudio route also goes through the device. SDL resamples if needed. */
    while (_this->spec.freq > max_rate()) {
        _this->spec.freq /= 2;
        if (_this->spec.samples > 64) _this->spec.samples /= 2;
    }
    _this->spec.format = AUDIO_S16LSB;
    _this->spec.channels = SDL_min(_this->spec.channels, 2);
    SDL_CalculateAudioSpec(&_this->spec);
    _this->hidden = (void *)SDL_malloc(_this->spec.size);
    if (!_this->hidden) {
        return SDL_OutOfMemory();
    }
    jam_audio_open(_this->spec.freq, _this->spec.channels);
    return 0;
}

static void JAM_CloseAudio(SDL_AudioDevice *_this)
{
    SDL_free(_this->hidden);
}

static Uint8 *JAM_GetAudioBuffer(SDL_AudioDevice *_this)
{
    return (Uint8 *)_this->hidden;
}

static void JAM_PlayAudio(SDL_AudioDevice *_this)
{
    jam_audio_play((const int16_t *)_this->hidden, _this->spec.samples);
}

static void JAM_WaitAudio(SDL_AudioDevice *_this)
{
    jam_audio_wait();
}

static SDL_bool JAM_AudioInit(SDL_AudioDriverImpl *impl)
{
    SDL_SetHint(SDL_HINT_AUDIO_RESAMPLING_MODE, "linear"); /* anything but SDL's own */
    impl->OpenDevice = JAM_OpenAudio;
    impl->CloseDevice = JAM_CloseAudio;
    impl->GetDeviceBuf = JAM_GetAudioBuffer;
    impl->PlayDevice = JAM_PlayAudio;
    impl->WaitDevice = JAM_WaitAudio;
    impl->OnlyHasDefaultOutputDevice = SDL_TRUE;
    return SDL_TRUE;
}

AudioBootStrap DUMMYAUDIO_bootstrap = { "jam", "JAM sound", JAM_AudioInit, SDL_FALSE };

/* A lower rate costs less gas, in the program and in what goes out. JAM_AUDIO=12000 changes the limit. */
extern SDL_AudioDeviceID SDL_core_OpenAudioDevice(const char *, int, const SDL_AudioSpec *, SDL_AudioSpec *, int);

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired, SDL_AudioSpec *obtained, int allowed_changes)
{
    SDL_AudioSpec spec = *desired;
    while (spec.freq > max_rate() && spec.samples > 64 && (allowed_changes & SDL_AUDIO_ALLOW_FREQUENCY_CHANGE)) {
        spec.freq /= 2;
        spec.samples /= 2;
    }
    return SDL_core_OpenAudioDevice(device, iscapture, &spec, obtained, allowed_changes);
}

/* --- Resampling, see samplerate.h */

#define ONE (1ull << 32)

struct SRC_STATE {
    int channels;
    Uint64 position; /* in the input, with 32 bits of fraction */
};

SRC_STATE *src_new(int converter_type, int channels, int *error)
{
    SRC_STATE *state = SDL_calloc(1, sizeof(*state));
    if (state) {
        state->channels = channels;
    }
    return state;
}

SRC_STATE *src_delete(SRC_STATE *state)
{
    SDL_free(state);
    return NULL;
}

int src_reset(SRC_STATE *state)
{
    state->position = 0;
    return 0;
}

int src_process(SRC_STATE *state, SRC_DATA *data)
{
    const Uint64 step = (Uint64)(ONE / data->src_ratio + 0.5), end = data->input_frames * ONE;
    const int channels = state->channels;
    const Uint32 *from = (const Uint32 *)data->data_in;
    Uint32 *to = (Uint32 *)data->data_out;
    Uint64 position = state->position;
    long frame;
    int channel;
    for (frame = 0; frame < data->output_frames && position < end; frame++, position += step) {
        const Uint32 *sample = from + (position >> 32) * channels;
        for (channel = 0; channel < channels; channel++) {
            *to++ = sample[channel];
        }
    }
    state->position = position > end ? position - end : 0;
    data->input_frames_used = data->input_frames;
    data->output_frames_gen = frame;
    return 0;
}

int src_simple(SRC_DATA *data, int converter_type, int channels)
{
    SRC_STATE state = { channels, 0 };
    return src_process(&state, data);
}

const char *src_strerror(int error)
{
    return "";
}

/* --- Screen: windows have the size the program asks for; what goes out is at most 320x240 */

#define MAX_WIDTH 320
#define MAX_HEIGHT 240
#define FRAME_RATE 30

static int JAM_VideoInit(SDL_VideoDevice *_this)
{
    static const int sizes[][2] = { { 320, 240 }, { 320, 200 }, { 400, 300 }, { 512, 384 }, { 640, 400 },
                                    { 640, 480 }, { 800, 600 }, { 1024, 768 }, { 1280, 720 }, { 1280, 1024 } };
    SDL_DisplayMode mode;
    int i;
    SDL_zero(mode);
    mode.format = SCREEN_FORMAT;
    mode.refresh_rate = 60;
    for (i = 0; i < SDL_arraysize(sizes); i++) {
        mode.w = sizes[i][0];
        mode.h = sizes[i][1];
        if (i == 0 && SDL_AddBasicVideoDisplay(&mode) < 0) {
            return -1;
        }
        SDL_AddDisplayMode(&_this->displays[0], &mode);
    }
    return 0;
}

static void JAM_VideoQuit(SDL_VideoDevice *_this) {}

static int JAM_SetDisplayMode(SDL_VideoDevice *_this, SDL_VideoDisplay *display, SDL_DisplayMode *mode)
{
    return 0;
}

static int JAM_CreateWindow(SDL_VideoDevice *_this, SDL_Window *window)
{
    static SDL_bool opened;
    if (!opened) {
        const SDL_DisplayMode *desktop = &_this->displays[0].desktop_mode;
        const SDL_bool full = (window->flags & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
        const int w = full ? desktop->w : window->w, h = full ? desktop->h : window->h;
        const int shrink = SDL_max((w + MAX_WIDTH - 1) / MAX_WIDTH, (h + MAX_HEIGHT - 1) / MAX_HEIGHT);
        jam_video_open(w / shrink, h / shrink, FRAME_RATE);
        opened = SDL_TRUE;
    }
    SDL_SetKeyboardFocus(window);
    SDL_SetMouseFocus(window);
    return 0;
}

static int JAM_CreateFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, Uint32 *format, void **pixels, int *pitch)
{
    SDL_Surface *surface;
    int w, h;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    surface = SDL_CreateRGBSurfaceWithFormat(0, w, h, 0, SCREEN_FORMAT);
    if (!surface) {
        return -1;
    }
    jam_video_keep();
    SDL_FreeSurface(SDL_SetWindowData(window, SURFACE, surface));
    *format = SCREEN_FORMAT;
    *pixels = surface->pixels;
    *pitch = surface->pitch;
    return 0;
}

static void show(const SDL_Surface *surface)
{
    struct jam_picture picture = { surface->pixels, surface->pitch, surface->w, surface->h, JAM_RGB888 };
    switch (surface->format->format) {
    case SDL_PIXELFORMAT_RGB555:
    case SDL_PIXELFORMAT_ARGB1555: picture.format = JAM_RGB555; break;
    case SDL_PIXELFORMAT_RGB565: picture.format = JAM_RGB565; break;
    case SDL_PIXELFORMAT_BGR888:
    case SDL_PIXELFORMAT_ABGR8888: picture.format = JAM_BGR888; break;
    }
    jam_video_show(&picture);
    jam_video_wait();
}

static int JAM_UpdateFramebuffer(SDL_VideoDevice *_this, SDL_Window *window, const SDL_Rect *rects, int count)
{
    const SDL_Surface *surface = SDL_GetWindowData(window, SURFACE);
    if (!surface) {
        return SDL_SetError("The window has no surface");
    }
    show(surface);
    jam_video_keep();  /* The application can start drawing again immediately. */
    return 0;
}

static void JAM_DestroyFramebuffer(SDL_VideoDevice *_this, SDL_Window *window)
{
    jam_video_keep();
    SDL_FreeSurface(SDL_SetWindowData(window, SURFACE, NULL));
}

static void JAM_PumpEvents(SDL_VideoDevice *_this)
{
    struct jam_key key;
    while (jam_key_next(&key)) {
        const SDL_Scancode code = SDL_GetScancodeFromName(key.name);
        if (code != SDL_SCANCODE_UNKNOWN) {
            SDL_SendKeyboardKey(key.down ? SDL_PRESSED : SDL_RELEASED, code);
        }
    }
}

static void JAM_DeleteDevice(SDL_VideoDevice *device)
{
    SDL_free(device);
}

static SDL_VideoDevice *JAM_CreateDevice(void)
{
    SDL_VideoDevice *device = SDL_calloc(1, sizeof(*device));
    if (!device) {
        SDL_OutOfMemory();
        return NULL;
    }
    device->is_dummy = SDL_TRUE; /* no GPU: SDL must not use a renderer for the window's surface */
    device->VideoInit = JAM_VideoInit;
    device->VideoQuit = JAM_VideoQuit;
    device->PumpEvents = JAM_PumpEvents;
    device->SetDisplayMode = JAM_SetDisplayMode;
    device->CreateSDLWindow = JAM_CreateWindow;
    device->CreateWindowFramebuffer = JAM_CreateFramebuffer;
    device->UpdateWindowFramebuffer = JAM_UpdateFramebuffer;
    device->DestroyWindowFramebuffer = JAM_DestroyFramebuffer;
    device->free = JAM_DeleteDevice;
    return device;
}

VideoBootStrap DUMMY_bootstrap = { "jam", "JAM screen", JAM_CreateDevice, NULL };

/* --- Renderer: SDL's software one, with a shortcut: a texture that covers the whole window,
   which is how most old games draw, goes out as it is, without a copy */

extern SDL_RenderDriver SDL_SW_RenderDriver;

static int (*draw)(SDL_Renderer *renderer, SDL_RenderCommand *cmd, void *vertices, size_t size);
static int (*read_pixels)(SDL_Renderer *, const SDL_Rect *, Uint32, void *, int);
static void (*destroy_texture)(SDL_Renderer *renderer, SDL_Texture *texture);
static const SDL_Surface *whole_window;
static SDL_bool shown;

static SDL_bool is_opaque(const SDL_Surface *surface, const SDL_RenderCommand *cmd)
{
    return cmd->data.draw.blend == SDL_BLENDMODE_NONE ||
           (cmd->data.draw.blend == SDL_BLENDMODE_BLEND && surface->format->Amask == 0);
}

static SDL_bool is_plain(const SDL_RenderCommand *cmd)
{
    return (cmd->data.draw.r & cmd->data.draw.g & cmd->data.draw.b & cmd->data.draw.a) == 255;
}

static SDL_bool is_direct_format(const SDL_Surface *surface)
{
    switch (surface->format->format) {
    case SDL_PIXELFORMAT_RGB555:
    case SDL_PIXELFORMAT_ARGB1555:
    case SDL_PIXELFORMAT_RGB565:
    case SDL_PIXELFORMAT_RGB888:
    case SDL_PIXELFORMAT_ARGB8888:
    case SDL_PIXELFORMAT_BGR888:
    case SDL_PIXELFORMAT_ABGR8888: return SDL_TRUE;
    default: return SDL_FALSE;
    }
}

static SDL_bool covers_window(const SDL_Renderer *renderer, const SDL_RenderCommand *cmd, const SDL_Rect *from, const SDL_Rect *to)
{
    const SDL_Texture *texture = cmd->data.draw.texture;
    return from->x == 0 && from->y == 0 && from->w == texture->w && from->h == texture->h &&
           to->x == 0 && to->y == 0 && to->w == renderer->window->w && to->h == renderer->window->h;
}

typedef enum { NOTHING, WHOLE_WINDOW, SOMETHING } Effect;

/* Whether all that the commands do is to cover the window with a texture */
static Effect effect_of(const SDL_Renderer *renderer, const SDL_RenderCommand *cmd, const void *vertices, const SDL_Surface **surface)
{
    Effect effect = NOTHING;
    for (; cmd; cmd = cmd->next) {
        switch (cmd->command) {
        case SDL_RENDERCMD_NO_OP:
        case SDL_RENDERCMD_SETDRAWCOLOR:
            break;
        case SDL_RENDERCMD_SETVIEWPORT:
            if (cmd->data.viewport.rect.x || cmd->data.viewport.rect.y ||
                cmd->data.viewport.rect.w != renderer->window->w || cmd->data.viewport.rect.h != renderer->window->h) {
                return SOMETHING;
            }
            break;
        case SDL_RENDERCMD_SETCLIPRECT:
            if (cmd->data.cliprect.enabled) {
                return SOMETHING;
            }
            break;
        case SDL_RENDERCMD_CLEAR:
            effect = SOMETHING;
            break;
        case SDL_RENDERCMD_COPY: {
            /* See SW_QueueCopy: the source and then the destination */
            const SDL_Rect *rects = (const SDL_Rect *)((const Uint8 *)vertices + cmd->data.draw.first);
            *surface = cmd->data.draw.texture->driverdata;
            if (!covers_window(renderer, cmd, &rects[0], &rects[1]) || !is_direct_format(*surface) ||
                !is_opaque(*surface, cmd) || !is_plain(cmd)) {
                return SOMETHING;
            }
            effect = WHOLE_WINDOW;
            break;
        }
        default:
            return SOMETHING;
        }
    }
    return effect;
}

static int JAM_Draw(SDL_Renderer *renderer, SDL_RenderCommand *cmd, void *vertices, size_t size)
{
    const SDL_Surface *surface = NULL;
    const Effect effect = renderer->target ? SOMETHING : effect_of(renderer, cmd, vertices, &surface);
    if (renderer->target || effect == NOTHING) {
        return draw(renderer, cmd, vertices, size);
    }
    if (effect == SOMETHING && whole_window && !shown) {
        /* More is drawn on top of the texture */
        SDL_UpperBlitScaled((SDL_Surface *)whole_window, NULL, SDL_GetWindowSurface(renderer->window), NULL);
    }
    whole_window = effect == WHOLE_WINDOW ? surface : NULL;
    shown = SDL_FALSE;
    return whole_window ? 0 : draw(renderer, cmd, vertices, size);
}

static int JAM_ReadPixels(SDL_Renderer *renderer, const SDL_Rect *rect, Uint32 format, void *pixels, int pitch)
{
    if (!renderer->target && whole_window) {
        if (SDL_UpperBlitScaled((SDL_Surface *)whole_window, NULL, SDL_GetWindowSurface(renderer->window), NULL) < 0) {
            return -1;
        }
    }
    return read_pixels(renderer, rect, format, pixels, pitch);
}

static int JAM_Present(SDL_Renderer *renderer)
{
    show(whole_window ? whole_window : SDL_GetWindowSurface(renderer->window));
    jam_video_keep();
    shown = SDL_TRUE;
    return 0;
}

static void JAM_DestroyTexture(SDL_Renderer *renderer, SDL_Texture *texture)
{
    jam_video_keep();
    if (texture->driverdata == whole_window) {
        whole_window = NULL;
    }
    destroy_texture(renderer, texture);
}

static int JAM_CreateRenderer(SDL_Renderer *renderer, SDL_Window *window, Uint32 flags)
{
    if (SDL_SW_RenderDriver.CreateRenderer(renderer, window, flags) < 0) {
        return -1;
    }
    read_pixels = renderer->RenderReadPixels;
    renderer->RenderReadPixels = JAM_ReadPixels;
    draw = renderer->RunCommandQueue;
    destroy_texture = renderer->DestroyTexture;
    renderer->RunCommandQueue = JAM_Draw;
    renderer->DestroyTexture = JAM_DestroyTexture;
    renderer->RenderPresent = JAM_Present;
    renderer->info.flags |= SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC;
    return 0;
}

SDL_RenderDriver SW_RenderDriver = {
    JAM_CreateRenderer,
    { "jam",
      SDL_RENDERER_SOFTWARE | SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC | SDL_RENDERER_TARGETTEXTURE,
      7,
      { SDL_PIXELFORMAT_RGB888, SDL_PIXELFORMAT_ARGB8888, SDL_PIXELFORMAT_BGR888, SDL_PIXELFORMAT_ABGR8888,
        SDL_PIXELFORMAT_RGB565, SDL_PIXELFORMAT_RGB555, SDL_PIXELFORMAT_ARGB1555 },
      0,
      0 }
};

/* --- Files: everything is in the root directory */

char *SDL_GetBasePath(void)
{
    return SDL_strdup("/");
}

char *SDL_GetPrefPath(const char *organization, const char *application)
{
    return SDL_strdup("/");
}
