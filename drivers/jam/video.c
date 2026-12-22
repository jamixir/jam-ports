#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "corevm_guest.h"
#include "internal.h"
#include "jam.h"

#define SECOND 1000000000ull
#define REFRESH_RATE 60
#define COLORS 256

static int width, height, fps;
static struct {
	uint8_t palette[COLORS][3];
	uint8_t pixels[];
} *frame;

// --- Colors
//
// The palette fills up with the colors of the pictures as they come. A load takes 25 gas; four can
// run at the same time, as long as no branch comes between them, and a wide one costs the same as a
// narrow one. So pixels are read several at a time and looked up in groups, in one go, and only a
// group with a color that is not in the palette is looked at again.

#define GROUP 8
typedef uint64_t __attribute__((aligned(1), may_alias)) word;
// The compiler would start all the lookups of a group at once and run out of registers
#define IN_ORDER __asm__ volatile("" : : : "memory")
// ... and would test two conditions with two branches
static inline int once(int condition) {
	__asm__("" : "+r"(condition));
	return condition;
}
#define FULL (-1)

static enum jam_format table_format = JAM_INDEXED8;
static int colors_used;   // the first one is always black
static int fixed_frames;  // how many more frames to show with the fixed palette

// For 32-bit pixels, a hash table without collisions: a color is either in its slot or nowhere.
// Keys are colors shifted left by 8, and a slot holds a key and its index in the palette.
#define SLOT_BITS 14
static int32_t slots[1 << SLOT_BITS], keys[COLORS];
static uint64_t multiplier = 0x9e3779b97f4a7c15;

// For 16-bit pixels, an entry for every possible color, 0 if it is not in the palette
static uint8_t index_of_16[65536];

static void forget_colors(enum jam_format format) {
	if (table_format == JAM_RGB555 || table_format == JAM_RGB565) memset(index_of_16, 0, sizeof index_of_16);
	else memset(slots, 0, sizeof slots);
	memset(frame->palette[0], 0, 3);
	fixed_frames = 0;
	table_format = format;
	colors_used = 1;
}

static void split(uint32_t color, uint8_t rgb[3]) {
	switch (table_format) {
	case JAM_RGB555:
		rgb[0] = (color >> 10 & 31) * 255 / 31, rgb[1] = (color >> 5 & 31) * 255 / 31, rgb[2] = (color & 31) * 255 / 31;
		break;
	case JAM_RGB565:
		rgb[0] = (color >> 11) * 255 / 31, rgb[1] = (color >> 5 & 63) * 255 / 63, rgb[2] = (color & 31) * 255 / 31;
		break;
	case JAM_BGR888: rgb[0] = color, rgb[1] = color >> 8, rgb[2] = color >> 16; break;
	default: rgb[0] = color >> 16, rgb[1] = color >> 8, rgb[2] = color; break;
	}
}

static int add_color(uint32_t color) {
	if (colors_used == COLORS) return FULL;
	split(color, frame->palette[colors_used]);
	return colors_used++;
}

static inline int32_t *slot_of(int32_t *table, int64_t key, uint64_t k) {
	return &table[key * k >> (64 - SLOT_BITS)];
}

// The first slot is the one of black, which needs none: 0 is already its key and its index
static bool place(int index) {
	int32_t *slot = slot_of(slots, keys[index], multiplier);
	if (*slot || slot == slots) return false;
	*slot = keys[index] | index;
	return true;
}

static bool place_all(void) {
	memset(slots, 0, sizeof slots);
	for (int i = 1; i < colors_used; i++) if (!place(i)) return false;
	return true;
}

static int find_32(uint32_t color) {
	int32_t key = color << 8, slot = *slot_of(slots, key, multiplier);
	if ((uint32_t)(slot ^ key) < COLORS) return slot & (COLORS - 1);
	int index = add_color(color & 0xffffff);
	if (index == FULL) return FULL;
	keys[index] = key;
	if (!place(index))
		do multiplier = multiplier * 0x5851f42d4c957f2d | 1; while (!place_all());
	return index;
}

static int find_16(uint16_t color) {
	if (index_of_16[color] == 0) {
		int index = add_color(color);
		if (index == FULL) return FULL;
		index_of_16[color] = index;
	}
	return index_of_16[color];
}

// The next two convert whole groups, at least one, up to the first with a new color. They say where
// they stopped: a group with a new color has wrong pixels. One branch per group and no calls.

__attribute__((noinline)) static const uint32_t *known_32(uint8_t *to, const uint32_t *from, const uint32_t *last, int32_t *table, uint64_t k) {
	uint64_t wrong, indices = 0;
	do {
		wrong = 0;
#pragma clang loop unroll(full)
		for (int i = 0; i < GROUP; i += 2) {
			uint64_t two = *(const word *)&from[i];
			int64_t key = (int32_t)(two << 8), slot = *slot_of(table, key, k);
			wrong |= slot ^ key;
			indices = indices >> 8 | (uint64_t)slot << 56;
			key = (int32_t)(two >> 32 << 8), slot = *slot_of(table, key, k);
			wrong |= slot ^ key;
			indices = indices >> 8 | (uint64_t)slot << 56;
			IN_ORDER;
		}
		*(word *)to = indices;
		to += GROUP, from += GROUP;
	} while (once(from <= last & wrong < COLORS));
	return wrong < COLORS ? from : from - GROUP;
}

__attribute__((noinline)) static const uint16_t *known_16(uint8_t *to, const uint16_t *from, const uint16_t *last, const uint8_t *table) {
	uint64_t least, indices = 0;
	do {
		least = COLORS;
#pragma clang loop unroll(full)
		for (int i = 0; i < GROUP; i += 4) {
			uint64_t four = *(const word *)&from[i];
#pragma clang loop unroll(full)
			for (int j = 0; j < 64; j += 16) {
				uint64_t index = table[four >> j & 0xffff];
				least = index < least ? index : least;
				indices = indices >> 8 | index << 56;
			}
			IN_ORDER;
		}
		*(word *)to = indices;
		to += GROUP, from += GROUP;
	} while (once(from <= last & least != 0));
	return least ? from : from - GROUP;
}

static bool convert_row_32(uint8_t *to, const uint32_t *from, int count) {
	for (int x = 0; x < count;) {
		if (count - x >= GROUP) x = known_32(to + x, from + x, from + count - GROUP, slots, multiplier) - from;
		for (int end = x + GROUP; x < count && x < end; x++) {
			int index = find_32(from[x]);
			if (index == FULL) return false;
			to[x] = index;
		}
	}
	return true;
}

static bool convert_row_16(uint8_t *to, const uint16_t *from, int count) {
	for (int x = 0; x < count;) {
		if (count - x >= GROUP) x = known_16(to + x, from + x, from + count - GROUP, index_of_16) - from;
		for (int end = x + GROUP; x < count && x < end; x++) {
			int index = find_16(from[x]);
			if (index == FULL) return false;
			to[x] = index;
		}
	}
	return true;
}

// For pictures with too many colors: 8 levels of red, 8 of green and 4 of blue
static void convert_fixed(uint8_t *to, const void *from, int count) {
	uint8_t rgb[3];
	for (int i = 0; i < count; i++) {
		bool wide = table_format == JAM_RGB888 || table_format == JAM_BGR888;
		split(wide ? ((const uint32_t *)from)[i] : ((const uint16_t *)from)[i], rgb);
		to[i] = (rgb[0] & 0xe0) | rgb[1] >> 5 << 2 | rgb[2] >> 6;
	}
}

static void set_fixed_palette(void) {
	for (int i = 0; i < COLORS; i++) {
		frame->palette[i][0] = (i >> 5) * 255 / 7;
		frame->palette[i][1] = (i >> 2 & 7) * 255 / 7;
		frame->palette[i][2] = (i & 3) * 255 / 3;
	}
}

// --- Pictures

// The row of the picture that the screen shows at y, with as many pixels as the screen is wide
static const void *sample_row(const struct jam_picture *picture, int y) {
	static uint32_t row[4096];
	const void *from = (const uint8_t *)picture->pixels + (size_t)(y * picture->height / height) * picture->pitch;
	if (picture->width == width) return from;
	for (int x = 0, step = (picture->width << 16) / width, at = step / 2; x < width; x++, at += step) {
		if (picture->format == JAM_INDEXED8) ((uint8_t *)row)[x] = ((const uint8_t *)from)[at >> 16];
		else if (picture->format <= JAM_RGB565) ((uint16_t *)row)[x] = ((const uint16_t *)from)[at >> 16];
		else row[x] = ((const uint32_t *)from)[at >> 16];
	}
	return row;
}

static bool convert(const struct jam_picture *picture) {
	for (int y = 0; y < height; y++) {
		const void *from = sample_row(picture, y);
		uint8_t *to = frame->pixels + y * width;
		if (picture->format == JAM_INDEXED8) memcpy(to, from, width);
		else if (fixed_frames) convert_fixed(to, from, width);
		else if (picture->format <= JAM_RGB565 ? !convert_row_16(to, from, width) : !convert_row_32(to, from, width)) return false;
	}
	return true;
}

static void convert_any(const struct jam_picture *picture) {
	if (picture->format != table_format) forget_colors(picture->format);
	if (picture->format == JAM_INDEXED8)
		for (int i = 0; i < COLORS; i++) split(picture->colors[i], frame->palette[i]);
	if (fixed_frames && !--fixed_frames) forget_colors(picture->format);
	if (convert(picture)) return;
	// The palette filled up with colors of earlier pictures, or this one has too many
	forget_colors(picture->format);
	if (convert(picture)) return;
	fixed_frames = 2 * fps;
	set_fixed_palette();
	convert(picture);
}

// --- Frames

static struct jam_picture picture;
static bool is_new;  // the picture is not in the frame yet
static bool unsent;  // a kept picture can still be waiting for its first refresh
static uint64_t first_frame, frames;

void jam_video_keep(void) {
	if (is_new) convert_any(&picture);
	is_new = false;
}

static void send_frame(void) {
	jam_video_keep();
	corevm_yield_video_frame(frame, sizeof *frame + width * height, COREVM_VIDEO_RGB88_INDEXED8);
	unsent = false;
	frames++;
}

static void send_due_frames(uint64_t now) {
	while (now >= first_frame + frames * SECOND / fps) send_frame();
}

static void send_last_picture(void) {
	if (unsent) send_frame();
}

void jam_video_open(int w, int h, int rate) {
	const char *setting = getenv("JAM_VIDEO");
	width = w, height = h, fps = rate;
	if (setting && sscanf(setting, "%dx%d@%d", &width, &height, &fps) == 0) sscanf(setting, "@%d", &fps);
	if (width <= 0 || width > 4096 || height <= 0 || height > 4096 || fps <= 0 || fps > 1000) abort();
	jam_clock_moved = NULL;
	frames = 0;
	is_new = unsent = false;
	free(frame);
	frame = calloc(1, sizeof *frame + width * height);
	if (!frame) abort();
	forget_colors(JAM_INDEXED8);
	// CoreVM's codec costs more gas than sending the pixels as they are, and less room in the output of the package.
	// JAM_CODEC is its quantization: 0 to 14, best picture first
	const char *codec = getenv("JAM_CODEC");
	int quantization = codec ? atoi(codec) : -1;
	if (quantization > 14) abort();
	corevm_video_mode(&(struct CoreVmVideoMode){
		.width = width, .height = height, .refresh_rate = fps,
		.options = quantization < 0 ? COREVM_VIDEO_MODE_RAW : quantization | COREVM_VIDEO_MODE_CHROMA_SUBSAMPLING});
}

void jam_video_show(const struct jam_picture *new_picture) {
	picture = *new_picture;
	is_new = unsent = true;
	if (jam_clock_moved) return;
	first_frame = jam_clock_ns();
	jam_clock_moved = send_due_frames;
	static bool registered;
	if (!registered) registered = atexit(send_last_picture) == 0;
}

void jam_video_wait(void) {
	uint64_t now = jam_clock_ns(), refresh = now * REFRESH_RATE / SECOND + 1;
	jam_clock_sleep((refresh * SECOND + REFRESH_RATE - 1) / REFRESH_RATE - now);
}

void jam_video_wait_frame(void) {
	uint64_t now = jam_clock_ns(), next = first_frame + frames * SECOND / fps;
	jam_clock_sleep(next > now ? next - now : 0);
}
