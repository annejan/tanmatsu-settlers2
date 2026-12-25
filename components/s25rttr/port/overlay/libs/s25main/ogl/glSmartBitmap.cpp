// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port, see glSmartBitmap.h.

#include "glSmartBitmap.h"
#include "ogl/glArchivItem_BitmapBase.h"
#include "ogl/rd_sprites.h"
#include "libsiedler2/ArchivItem_Bitmap.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "s25util/colors.h"
#include <algorithm>
#include <array>
#include <map>
#include <vector>

static_assert(sizeof(void*) != 4 || sizeof(glSmartBitmap) == 16, "The Loader has 16,000 of these: keep them small");

namespace {
/// All layers. A bitmap's layers lie together; a place that got too small is kept for the next bitmap of its size.
struct LayerPool
{
    static constexpr unsigned MAX_LAYERS = 8;

    std::vector<glBitmapItem> items;
    std::array<std::vector<uint32_t>, MAX_LAYERS + 1> free;
    std::map<const rd_sprite*, std::unique_ptr<libsiedler2::baseArchivItem_Bitmap>> owned;

    uint32_t alloc(unsigned n)
    {
        if(!free[n].empty())
        {
            const uint32_t at = free[n].back();
            free[n].pop_back();
            return at;
        }
        const auto at = static_cast<uint32_t>(items.size());
        items.resize(items.size() + n);
        return at;
    }
};

/// Never destroyed: the global Loader and its bitmaps may go after it
LayerPool& pool()
{
    static LayerPool& instance = *new LayerPool;
    return instance;
}
} // namespace

void glSmartBitmap::reset()
{
    if(numLayers_)
    {
        LayerPool& p = pool();
        for(unsigned i = firstLayer_; i < firstLayer_ + numLayers_; ++i)
        {
            if(p.items[i].isOwning)
                p.owned.erase(p.items[i].sprite);
        }
        p.free[numLayers_].push_back(firstLayer_);
    }
    firstLayer_ = numLayers_ = hasPlayer_ = 0;
    originX_ = originY_ = 0;
    width_ = height_ = 0;
}

void glSmartBitmap::addLayer(glArchivItem_BitmapBase* bmp, glBitmapItemType type, int nyOffset, bool isOwning)
{
    const rd_sprite* sprite = bmp ? bmp->getSprite() : nullptr;
    if(!sprite || numLayers_ == LayerPool::MAX_LAYERS)
        return;

    glBitmapItem item;
    item.sprite = sprite;
    item.x = static_cast<int16_t>(sprite->x - bmp->getNx());
    item.y = static_cast<int16_t>(sprite->y - (bmp->getNy() - nyOffset));
    item.palette = static_cast<uint8_t>(bmp->getPaletteNumber());
    item.type = type;
    item.isOwning = isOwning;

    // Origin and end of all layers together
    int x0 = item.x, y0 = item.y, x1 = item.x + sprite->w, y1 = item.y + sprite->h;
    if(numLayers_)
    {
        x0 = std::min(x0, -originX_);
        y0 = std::min(y0, -originY_);
        x1 = std::max(x1, width_ - originX_);
        y1 = std::max(y1, height_ - originY_);
    }
    originX_ = static_cast<int16_t>(-x0);
    originY_ = static_cast<int16_t>(-y0);
    width_ = static_cast<uint16_t>(x1 - x0);
    height_ = static_cast<uint16_t>(y1 - y0);
    if(type == glBitmapItemType::PlayerBitmap)
        hasPlayer_ = 1;

    LayerPool& p = pool();
    const uint32_t at = p.alloc(numLayers_ + 1);
    const auto old = p.items.begin() + firstLayer_;
    // A shadow is only seen where nothing else is drawn
    const unsigned place = type == glBitmapItemType::ShadowBitmap ? 0 : numLayers_;
    std::copy(old, old + place, p.items.begin() + at);
    std::copy(old + place, old + numLayers_, p.items.begin() + at + place + 1);
    p.items[at + place] = item;
    if(numLayers_)
        p.free[numLayers_].push_back(firstLayer_);
    firstLayer_ = at;
    numLayers_ = numLayers_ + 1;
}

void glSmartBitmap::add(libsiedler2::ArchivItem_Bitmap_Player* bmp, int nyOffset)
{
    addLayer(dynamic_cast<glArchivItem_BitmapBase*>(bmp), glBitmapItemType::PlayerBitmap, nyOffset, false);
}

void glSmartBitmap::add(libsiedler2::baseArchivItem_Bitmap* bmp)
{
    addLayer(dynamic_cast<glArchivItem_BitmapBase*>(bmp), glBitmapItemType::Normal, 0, false);
}

void glSmartBitmap::add(std::unique_ptr<libsiedler2::baseArchivItem_Bitmap> bmp)
{
    auto* base = dynamic_cast<glArchivItem_BitmapBase*>(bmp.get());
    if(!base)
        return;
    const unsigned before = numLayers_;
    addLayer(base, glBitmapItemType::Normal, 0, true);
    if(numLayers_ == before)
        return;
    base->dropPixels();
    pool().owned[base->getSprite()] = std::move(bmp);
}

void glSmartBitmap::addShadow(libsiedler2::baseArchivItem_Bitmap* bmp)
{
    addLayer(dynamic_cast<glArchivItem_BitmapBase*>(bmp), glBitmapItemType::ShadowBitmap, 0, false);
}

void glSmartBitmap::drawPercent(DrawPoint drawPt, unsigned percent, unsigned color, unsigned player_color)
{
    // nothing to draw?
    if(!percent || !rd_screen.px)
        return;
    RTTR_Assert(percent <= 100);

    // The first line to draw, rounded
    const int startY = (height_ * (100 - static_cast<int>(percent)) + 50) / 100 - originY_;
    const unsigned alpha = getAlpha(color);

    const glBitmapItem* layer = &pool().items[firstLayer_];
    for(const glBitmapItem* const end = layer + numLayers_; layer != end; ++layer)
    {
        const rd_sprite* const s = layer->sprite;
        const int x = drawPt.x + layer->x, y = drawPt.y + layer->y, row0 = startY - layer->y;
        if(layer->type == glBitmapItemType::ShadowBitmap)
        {
            rd_sprite_solid(&rd_screen, s, x, y, row0, s->h, (0x40 * alpha / 0xFF) << 24);
            continue;
        }
        const uint16_t* const pal = rd_tint(layer->palette, color, 1);
        const uint16_t* const shade =
          layer->type == glBitmapItemType::PlayerBitmap ? rd_shades(player_color ? player_color : color) : nullptr;
        if(alpha == 0xFF)
            rd_sprite_draw(&rd_screen, s, x, y, row0, s->h, pal, shade);
        else
            rd_sprite_alpha(&rd_screen, s, x, y, row0, s->h, pal, shade, alpha);
    }
}

void glSmartBitmap::drawRect(const Rect& dstArea, const Rect& srcArea, unsigned color, unsigned player_color)
{
    if(!numLayers_ || !rd_screen.px)
        return;
    rd_rect dst = toRdRect(dstArea);
    dst.x -= originX_;
    dst.y -= originY_;
    const rd_rect src = toRdRect(srcArea);
    const unsigned alpha = getAlpha(color);
    for(unsigned i = firstLayer_; i < firstLayer_ + numLayers_; ++i)
    {
        const glBitmapItem& layer = pool().items[i];
        const bool shadow = layer.type == glBitmapItemType::ShadowBitmap;
        rd_sprite_scaled(&rd_screen, layer.sprite, layer.x + originX_, layer.y + originY_, width_, height_, dst, src,
                         rd_tint(layer.palette, color, 1), rd_shades(player_color ? player_color : color), alpha,
                         shadow ? (0x40 * alpha / 0xFF) << 24 : 0);
    }
}
