// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// The terrain around the view as a picture that scrolls: 1024x512 pixels of
// the map, wrapped at both ends, in blocks of 64x32. Only blocks that came
// into view, changed or have moving water are drawn again.
//
// A frame: plan(), then refresh() of each run, then copy(). Runs do not touch
// each other's blocks, so two cores may take them from one list, each with its
// own Ctx. copy() can be called for parts of the view. In its place a DMA can
// run job(), see terr_dma.h.
#pragma once

#include "terr_core.h"
#include "terr_dma.h"
#include <array>
#include <vector>

namespace terr {
class TileCache
{
public:
    static constexpr int BW = 64, BH = 32, GX = 16, GY = 16, W = BW * GX, H = BH * GY;
    // Views up to this size fit at every offset
    static constexpr int MAX_VIEW_W = W - BW, MAX_VIEW_H = H - BH;

    // Blocks [bx, bx + n) of row by, next to each other in the picture too
    struct Run
    {
        int bx, by, n;
    };
    using Runs = std::array<Run, GX * GY / 2 + GY>;

    TileCache(int mapW, int mapH); // in pixels
    TileCache(const TileCache&) = delete; // px_ points into store_
    TileCache& operator=(const TileCache&) = delete;

    // These pixels of the map changed. Any part may be past the map's end.
    void mark(int x0, int y0, int x1, int y1);
    void markAll();
    // Moving terrain has its next picture
    void nextAnimation();

    // (ox, oy): the place on the map of the view's pixel (0, 0). Returns the number of runs.
    unsigned plan(const Clip& view, int ox, int oy, Runs& runs);
    void refresh(Ctx& c, const Run& run);
    // Lines [y0, y1) of the view, inside its clip
    void copy(uint16_t* dst, int stride, const Clip& view, int y0, int y1) const;
    // The whole view, for dmaStart(). refresh() may not run before the copy is done.
    CopyJob job(uint16_t* dst, int stride, const Clip& view) const;
    uint32_t& dirtyRows() { return dirtyRows_; }

private:
    struct Tile
    {
        int x, y; // block numbers
        uint32_t frame;
        bool valid, moving;
    };
    Tile& tile(int bx, int by) { return tiles_[(by & (GY - 1)) * GX + (bx & (GX - 1))]; }
    void moveWindow(int bx, int by);

    int mapW_, mapH_;
    int ox_ = 0, oy_ = 0;     // the last view, without a jump at the map's seam
    int winX_ = 0, winY_ = 0; // first block of the GX x GY that can be valid
    // The picture, from a multiple of 128 bytes on: a line of a block is then one line of the L2 cache
    static constexpr size_t ALIGN = 128;
    std::vector<uint16_t> store_;
    uint16_t* px_;
    uint32_t dirtyRows_ = 0; // bit n: row n of the blocks was in a run since the last copy by DMA
    std::array<Tile, GX * GY> tiles_{};

    // Moving blocks are drawn again spread over the frames of an animation step
    uint32_t anim_ = 0;
    int framesOfStep_ = 6, frameInStep_ = 0;
    int sweep_ = 0; // where the last frame stopped
};
} // namespace terr
