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

// A sprite: the lines of the visible part, each a list of runs
//   { skip, type << 6 | n, data... }     n = 1..63
// and { 0, 0 } at the end of a line; { skip, 0 } with skip > 0 only skips.
//   type 0: n palette numbers   1: n player shades (0..3)   2: shadow, no data
typedef struct {
    int16_t         x, y;  // the visible part's place in the full bitmap
    uint16_t        w, h;  // its size
    const uint32_t* rows;  // h offsets into ops
    const uint8_t*  ops;
} rd_sprite;

// The hot path: unscaled, lines [row0, row1) of the sprite, with its visible
// part's corner at (x, y) in engine coordinates.
void rd_sprite_draw(const rd_target* t, const rd_sprite* s, int x, int y, int row0, int row1, const uint16_t pal[256],
                    const uint16_t shade[4]);

static inline uint16_t rd_rgb565(unsigned r, unsigned g, unsigned b) {
    return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3);
}

// Black with alpha 0x40, as every shadow of the game.
static inline uint16_t rd_shadow565(uint16_t d) {
    return (uint16_t)(d - ((d >> 2) & 0x39E7));
}

#ifdef __cplusplus
}
#endif
