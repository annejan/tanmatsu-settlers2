// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The rasteriser of the terrain: triangles of the map's nodes and roads, as
// RGB565. No heap, no OS and no engine types: the caller owns all memory.
//
// At zoom 1 a node's neighbours are always 28 or 56 pixels away in x, and
// height moves a pixel only in y. So each terrain is kept as a ready triangle
// with one column of texels for each screen column ("canonical picture"),
// stored column by column.
//
// A picture does not depend on the clip: the same view drawn in parts, in any
// order and on two cores, gives the same pixels. The cache of
// TerrainRenderer.cpp needs that. Each core needs its own Ctx.
#pragma once

#include <stdint.h>

namespace terr {
constexpr int TRW = 56, TRH = 28, HF = 5;               // size of a triangle, pixels a height step
constexpr int COLS = 64, VSH = 5, ROWS = 1 << VSH;      // canonical picture: columns, texels in a column
constexpr int PIC = COLS * ROWS;                        // its bytes
constexpr int LEVELS = 64;                              // steps of light, each 256 RGB565 colours
constexpr int MAX_TERRAINS = 32, MAX_EDGES = 31;        // limits of the composite key
constexpr unsigned SLOTS = 192;                         // composite cache
constexpr int RECIPS = 512;
constexpr int ROAD_KINDS = 4, ROAD_W = 64, ROAD_PIC = ROAD_W * 16;

struct Node
{
    uint8_t alt, light; // light: 0..255 is the factor 0..the highest one
    uint8_t t1, t2;     // terrain below and right below, numbers of this map
};
struct Slot
{
    uint32_t key, used;
};
struct Ctx
{
    // Shared, nobody may change it while a core draws. The pictures start at multiples of 4 bytes.
    const Node* nodes;
    int32_t w, h, maxAlt;
    const uint16_t* light;   // [LEVELS][256]
    const int32_t* recip;    // [RECIPS], see makeRecip
    const uint8_t* base;     // [terrain * 2 + usd][PIC]
    const uint8_t* over;     // [(edge * 2 + usd) * 3 + side][PIC], 0 is clear
    const uint8_t* edgeOver; // [a * 32 + b]: the edge that terrain a draws over b, plus 1, or 0
    const uint8_t* roads;    // a node's roads to E, SE and SW, 2 bits each: 0 none, 1 normal, 2 donkey, 3 boat
    const uint8_t* roadTex;  // [ROAD_KINDS][ROAD_PIC], 0 is clear: normal, donkey, boat, mountain
    uint32_t animMask;       // bit t: terrain t moves
    uint32_t mountainMask;   // bit t: roads next to terrain t have the mountain picture

    // Of this core alone
    uint8_t* comp; // [SLOTS][PIC]: base with its edges
    Slot* slots;   // [SLOTS], zero at the start
    uint32_t tick, built;
    uint32_t animCols; // out: bit n: a moving triangle touches x = clip.x0 + 64n .. + 63
#ifdef TERR_STATS
    uint32_t tris, rows, pixels;
#endif
};
struct Clip
{
    int32_t x0, y0, x1, y1; // in pixels of the destination
};

void makeRecip(int32_t recip[RECIPS]);

// The triangles and roads in the clip. dst is the pixel (0, 0) of the view;
// (ox, oy) is that pixel's place on the map, which may be negative or past the
// map's end.
void draw(Ctx& c, uint16_t* dst, int32_t stride, const Clip& clip, int32_t ox, int32_t oy);
} // namespace terr
