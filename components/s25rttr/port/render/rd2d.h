// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The software renderer's core: sprites, rectangles and lines into one
// RGB565 picture. The engine's ogl/ classes (port/overlay/libs/s25main/ogl)
// and the terrain (port/terrain) draw through rd_screen, and nothing else
// writes the picture: a later step can then draw in bands or on the other
// core with a change in one place.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Where drawing goes. Engine coordinates plus (ox, oy) are picture
// coordinates; only pixels in [cx0, cx1) x [cy0, cy1) are written. The clip
// is always inside the picture.
typedef struct {
    uint16_t* px;      // the picture, NULL when there is none
    int       stride;  // pixels from one line to the next
    int       width, height;
    int       cx0, cy0, cx1, cy1;
    int       ox, oy;
} rd_target;

extern rd_target rd_screen;

// The video driver gives the picture of the next frame here, once before the
// first frame and then at every swap. Sets the clip to the whole picture and
// the origin to 0.
void rd_set_picture(uint16_t* px, int stride, int width, int height);

// Lines that are not painted yet. The copy of the terrain runs beside the
// drawing (port/terrain/terr_dma.h), and the black of an empty picture is
// written only where nothing opaque comes over it. Until then the lines from
// rd_lines on are "open": nobody may read or write them. Every function here
// calls rd_need() first; so must all other code that touches the pixels.
#define RD_ALL 0x7FFFFFFF
extern int rd_lines;
void       rd_need_slow(int line);
// Returns when the lines [0, line) are painted.
static inline void rd_need(int line) {
    if (line > rd_lines) {
        rd_need_slow(line);
    }
}
// Opens all lines. paint(line) makes at least the lines [0, line) ready and returns how many are.
void rd_open(int (*paint)(int line));
// Call it before the picture goes to the panel: paints what is still open.
// Until the first call nothing stays open, because nobody would close it.
void rd_finish(void);
extern bool rd_can_open;

// A sprite: the lines of the visible part, each a list of runs
//   { skip, type << 6 | n, data... }     n = 1..63
// and { 0, 0 } at the end of a line; { skip, 0 } with skip > 0 only skips.
//   type 0: n palette numbers   1: n player shades (0..3)   2: shadow, no data
typedef struct {
    int16_t         x, y;  // the visible part's place in the full bitmap
    uint16_t        w, h;  // its size
    const uint32_t* rows;  // h offsets into ops; NULL: the lines follow each other from ops on
    const uint8_t*  ops;
} rd_sprite;

// The hot path: unscaled, lines [row0, row1) of the sprite, with its visible
// part's corner at (x, y) in engine coordinates. pal NULL leaves out the
// palette pixels, shade NULL the player pixels.
void rd_sprite_draw(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, const uint16_t pal[256],
                    const uint16_t shade[4]);

static inline uint16_t rd_rgb565(unsigned r, unsigned g, unsigned b) {
    return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}

// Black with alpha 0x40, as every shadow of the game.
static inline uint16_t rd_shadow565(uint16_t d) {
    return (uint16_t)(d - ((d >> 2) & 0x39E7));
}

// Colours below are the engine's: 0xAARRGGBB.

// Every pixel of the sprite, of any type, in this one colour: 0x40000000 for a shadow, light grey for smoke.
void rd_sprite_solid(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, uint32_t color);

// As rd_sprite_draw, blended. Slower; smoke, fading fields and fading text.
void rd_sprite_alpha(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, const uint16_t pal[256],
                     const uint16_t shade[4], unsigned alpha);

// The rectangle src of a picture onto the rectangle dst of the target. A src
// that leaves the picture wraps around as an OpenGL texture does: after the
// size rounded up to a power of two, with nothing between the picture's end
// and that size.
typedef struct {
    int x, y, w, h;
} rd_rect;

// Scaled (nearest) or wrapped sprite. The visible part's corner is at (sx, sy)
// of a picture of sw x sh. alpha as in rd_sprite_alpha. solid: 0, or the colour as in rd_sprite_solid.
void rd_sprite_scaled(const rd_target* t, const rd_sprite* s, int sx, int sy, int sw, int sh, rd_rect dst, rd_rect src,
                      const uint16_t pal[256], const uint16_t shade[4], unsigned alpha, uint32_t solid);

// A picture as pixels: 1 byte (palette number) or 4 bytes (0xAARRGGBB) each.
typedef struct {
    const void* px;
    int         w, h;
    int         bytes;  // 1 or 4
    int         key;    // the transparent palette number, -1 for none
    bool        smooth;  // 4 bytes only: interpolate when scaled
} rd_image;

// pal is used for 1 byte, color and light (1 or 2: twice as bright) for 4
// bytes; for 1 byte they are in pal already (rd_tint).
void rd_image_draw(const rd_target* t, const rd_image* img, rd_rect dst, rd_rect src, const uint16_t pal[256],
                   uint32_t color, int light);

void rd_fill(const rd_target* t, int x0, int y0, int x1, int y1, uint32_t color);
void rd_line(const rd_target* t, int x0, int y0, int x1, int y1, int width, uint32_t color);
// The two black sides of a 3D border, 2 pixels wide with their corners cut:
// right and bottom when elevated, else left and top.
void rd_border3d(const rd_target* t, int x0, int y0, int x1, int y1, bool elevated);

// Palettes. Equal ones are kept once and stay until the program ends.
typedef struct {
    uint16_t px[256];
    uint8_t  rgb[256][3];
} rd_palette;
#define RD_PALETTES 255
// rgb: 256 times red, green, blue. Returns the palette's number, RD_PALETTES when all are taken.
unsigned rd_palette_add(const uint8_t* rgb);
const rd_palette* rd_palette_get(unsigned number);

// The palette times a colour (its alpha is not used) times light (1 or 2).
// The table is good until 7 other ones were asked for.
const uint16_t* rd_tint(unsigned palette, uint32_t color, int light);
// The four player shades times a colour. Good until 15 other colours were asked for.
const uint16_t* rd_shades(uint32_t color);
// The greys that stand for the player shades 0..3; from the palette "colors". Default 255, 232, 184, 156.
void rd_set_greys(const uint8_t greys[4]);

// Makes a sprite, one block to free with rd_sprite_free. idx: palette
// numbers, player: 0..3 or 0xFF for none, or NULL; key: the transparent
// number or -1. shadow: every visible pixel becomes a shadow pixel. NULL when
// there is no memory. A sprite without a visible pixel has w = h = 0.
rd_sprite* rd_sprite_pack(const uint8_t* idx, const uint8_t* player, int w, int h, int key, bool shadow);
void rd_sprite_free(rd_sprite* s);
// The number of bytes of a sprite's block, for a copy.
size_t rd_sprite_bytes(const rd_sprite* s);
rd_sprite* rd_sprite_copy(const rd_sprite* s);
// The same into dst (aligned for a pointer, rd_sprite_bytes long).
rd_sprite* rd_sprite_copy_to(const rd_sprite* s, void* dst);
// Writes the sprite's pixels back: idx (w bytes a line) of a picture that is
// filled with the transparent number; a shadow pixel becomes shadow_index.
void rd_sprite_unpack(const rd_sprite* s, uint8_t* idx, uint8_t* player, int w, uint8_t shadow_index);

// What one frame cost; rd_set_picture starts a new count. For the heartbeat line.
typedef struct {
    uint32_t sprites, culled, pixels, images, image_pixels;
} rd_counters;
extern rd_counters rd_last_frame;

#ifdef __cplusplus
}
#endif
