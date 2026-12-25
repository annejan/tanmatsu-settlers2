// Software terrain for The Settlers II: canonical triangle textures, one light table, RGB565 out.
// No OS calls, no heap: the caller owns all memory. Compiles for the host and for the badge.
#pragma once
#include <stdint.h>
namespace terr {
constexpr int TRW = 56, TRH = 28, HF = 5;
#ifndef TERR_VSH
#define TERR_VSH 5
#endif
constexpr int COLS = 64, VSH = TERR_VSH, ROWS = 1 << VSH; // one column per screen pixel, ROWS texels per column
constexpr int PIC = COLS * ROWS;             // bytes of one canonical triangle
constexpr int LEVELS = 64;                   // light rows of 256 RGB565 colours
constexpr unsigned KEYS = 512, SLOTS = 192;  // composite cache
struct Node { uint8_t alt, light, t1, t2; }; // light: 0..255 = factor 0..LMAX; t*: local terrain index
struct Slot { uint32_t key; uint32_t used; };
struct Ctx
{
    const Node* nodes; int32_t w, h; int32_t maxAlt;
    const uint16_t* light;                   // [LEVELS][256], in internal RAM
    const uint8_t* base;                     // [terrain*2 + usd][PIC]
    const uint8_t* over;                     // [(edge*2 + usd)*3 + side][PIC], 0 = clear
    const uint8_t* edgeOver;                 // [32*32]: edge+1 that a draws over b, or 0
    uint8_t* comp;                           // [SLOTS][PIC]
    Slot* slots;                             // [SLOTS]
    uint32_t animMask;                       // bit t: terrain t moves
    uint32_t tick, built, tris, rows, pixels;
    uint32_t animCols;                       // out: bit n: an animated triangle touched x k.x0 + 64n .. +63
};
struct Clip { int32_t x0, y0, x1, y1; };     // in destination pixels
// dst: pixel (0,0) of the view; ox, oy: view offset in map pixels (may be negative or past the map)
// A road: 64x16 keyed texture on the parallelogram p, p+b, p+b+e, p+e; b runs over the 16 texels, e over the 64
void road(Ctx& c, uint16_t* dst, int32_t stride, const Clip& clip, int32_t px, int32_t py, int32_t bx, int32_t by,
          int32_t ex, int32_t ey, const uint8_t* tex, int32_t l0, int32_t l1);
void draw(Ctx& c, uint16_t* dst, int32_t stride, const Clip& clip, int32_t ox, int32_t oy);
}
