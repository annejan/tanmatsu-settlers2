// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "terr_cache.h"
#include <algorithm>
#include <cstring>

namespace terr {
namespace {
// The most moving blocks that one frame draws again. A view of only water has
// up to 224: it moves slower than 5 times a second when there are fewer than
// 5 frames in a step, but the frame rate does not fall further.
constexpr int MAX_MOVING = 48;
// Left when the frame has other blocks to draw, so that water moves while the view scrolls
constexpr int MIN_MOVING = 8;

int floorDiv(int a, int b)
{
    return a >= 0 ? a / b : -((b - 1 - a) / b);
}
// The copy of v, on a ring of n, that is nearest to `to`
int nearest(int v, int to, int n)
{
    return v + floorDiv(to - v + n / 2, n) * n;
}
} // namespace

TileCache::TileCache(int mapW, int mapH) : mapW_(mapW), mapH_(mapH), store_(size_t(W) * H + ALIGN / 2)
{
    const auto at = reinterpret_cast<uintptr_t>(store_.data());
    px_ = store_.data() + ((at + ALIGN - 1) / ALIGN * ALIGN - at) / 2;
}

void TileCache::mark(int x0, int y0, int x1, int y1)
{
    const int left = winX_ * BW, top = winY_ * BH;
    // The window can show a place of the map more than once
    for(int dy = nearest(y0, top + H, mapH_) - y0 + mapH_; y1 + dy > top; dy -= mapH_)
        for(int dx = nearest(x0, left + W, mapW_) - x0 + mapW_; x1 + dx > left; dx -= mapW_)
        {
            const int bx0 = std::max(floorDiv(x0 + dx, BW), winX_), bx1 = std::min(floorDiv(x1 - 1 + dx, BW), winX_ + GX - 1);
            const int by0 = std::max(floorDiv(y0 + dy, BH), winY_), by1 = std::min(floorDiv(y1 - 1 + dy, BH), winY_ + GY - 1);
            for(int by = by0; by <= by1; ++by)
                for(int bx = bx0; bx <= bx1; ++bx)
                    tile(bx, by).valid = false;
        }
}

void TileCache::markAll()
{
    for(Tile& t : tiles_)
        t.valid = false;
}

void TileCache::nextAnimation()
{
    ++anim_;
    framesOfStep_ = std::max(frameInStep_, 1);
    frameInStep_ = 0;
}

void TileCache::moveWindow(int bx, int by)
{
    if(bx == winX_ && by == winY_)
        return;
    winX_ = bx;
    winY_ = by;
    // mark() does not see blocks outside, so they are lost
    for(Tile& t : tiles_)
        t.valid = t.valid && t.x >= bx && t.x < bx + GX && t.y >= by && t.y < by + GY;
}

unsigned TileCache::plan(const Clip& view, int ox, int oy, Runs& runs)
{
    // At the map's seam the offset jumps by the map's size
    ox_ = nearest(ox, ox_, mapW_);
    oy_ = nearest(oy, oy_, mapH_);
    const int bx0 = floorDiv(ox_ + view.x0, BW), nx = floorDiv(ox_ + view.x1 - 1, BW) - bx0 + 1;
    const int by0 = floorDiv(oy_ + view.y0, BH), ny = floorDiv(oy_ + view.y1 - 1, BH) - by0 + 1;
    moveWindow(bx0 - (GX - nx) / 2, by0 - (GY - ny) / 2);

    std::array<bool, GX * GY> need;
    std::array<uint8_t, GX * GY> late; // blocks with an old picture of the animation
    int numNeed = 0, numLate = 0;
    for(int i = 0; i < nx * ny; ++i)
    {
        const int bx = bx0 + i % nx, by = by0 + i / nx;
        const Tile& t = tile(bx, by);
        need[i] = !t.valid || t.x != bx || t.y != by;
        if(need[i])
            ++numNeed;
        else if(t.moving && t.frame != anim_)
            late[numLate++] = uint8_t(i);
    }
    if(numLate)
    {
        const int framesLeft = std::max(framesOfStep_ - frameInStep_, 1);
        int budget = std::min((numLate + framesLeft - 1) / framesLeft, MAX_MOVING);
        budget = std::min(numLate, std::max(budget - numNeed, MIN_MOVING));
        // Go on where the last frame stopped: with too few frames in a step every block still gets its turn
        const int first = int(std::lower_bound(late.begin(), late.begin() + numLate, sweep_) - late.begin());
        for(int i = 0; i < budget; ++i)
        {
            const int l = late[(first + i) % numLate];
            need[l] = true;
            sweep_ = l + 1;
        }
    }
    ++frameInStep_;

    unsigned n = 0;
    for(int y = 0; y < ny; ++y)
        for(int x = 0; x < nx; ++x)
        {
            if(!need[y * nx + x])
                continue;
            const int from = x;
            while(x + 1 < nx && need[y * nx + x + 1] && ((bx0 + x + 1) & (GX - 1)))
                ++x;
            runs[n++] = {bx0 + from, by0 + y, x + 1 - from};
            dirtyRows_ |= 1u << ((by0 + y) & (GY - 1));
        }
    return n;
}

void TileCache::refresh(Ctx& c, const Run& r)
{
    const int cx = (r.bx & (GX - 1)) * BW, cy = (r.by & (GY - 1)) * BH;
    c.animCols = 0;
    draw(c, px_, W, {cx, cy, cx + r.n * BW, cy + BH}, r.bx * BW - cx, r.by * BH - cy);
    for(int i = 0; i < r.n; ++i)
        tile(r.bx + i, r.by) = {r.bx + i, r.by, anim_, true, (c.animCols >> i & 1) != 0};
}

void TileCache::copy(uint16_t* dst, int stride, const Clip& view, int y0, int y1) const
{
    copyLines(job(dst, stride, view), std::max(y0, int(view.y0)) - view.y0, std::min(y1, int(view.y1)) - view.y0);
}

CopyJob TileCache::job(uint16_t* dst, int stride, const Clip& view) const
{
    return {dst + view.y0 * stride + view.x0, stride, view.x1 - view.x0, view.y1 - view.y0, px_,
            (ox_ + view.x0) & (W - 1), (oy_ + view.y0) & (H - 1)};
}

void copyLines(const CopyJob& j, int y0, int y1)
{
    constexpr int W = TileCache::W, H = TileCache::H;
    const int n0 = std::min(j.width, W - j.sx);
    for(int y = y0; y < y1; ++y)
    {
        const uint16_t* s = j.src + size_t((j.sy + y) & (H - 1)) * W;
        uint16_t* d = j.dst + y * j.stride;
        std::memcpy(d, s + j.sx, size_t(n0) * 2);
        std::memcpy(d + n0, s, size_t(j.width - n0) * 2);
    }
}
} // namespace terr
