// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: 16 bytes on the badge (there are about 16,000 of them). The layers are in one pool,
// the shadow first: drawn one after the other they give the same picture as upstream's composed texture.

#pragma once

#include "DrawPoint.h"
#include "ITexture.h"
#include "ogl/glBitmapItem.h"
#include <cstdint>
#include <memory>

namespace libsiedler2 {
class baseArchivItem_Bitmap;
class ArchivItem_Bitmap_Player;
} // namespace libsiedler2

class glArchivItem_BitmapBase;

class glSmartBitmap : public ITexture
{
    int16_t originX_ = 0, originY_ = 0;
    uint16_t width_ = 0, height_ = 0;
    /// Place of the layers in the pool
    uint32_t firstLayer_ : 24;
    uint32_t numLayers_ : 7;
    uint32_t hasPlayer_ : 1;

    void addLayer(glArchivItem_BitmapBase* bmp, glBitmapItemType type, int nyOffset, bool isOwning);
    void drawRect(const Rect& dstArea, const Rect& srcArea, unsigned color, unsigned player_color);

public:
    glSmartBitmap() : firstLayer_(0), numLayers_(0), hasPlayer_(0) {}
    glSmartBitmap(const glSmartBitmap&) = delete;
    glSmartBitmap& operator=(const glSmartBitmap&) = delete;
    ~glSmartBitmap() { reset(); }
    void reset();

    Position getOrigin() const override { return Position(originX_, originY_); }
    Extent getSize() const override { return Extent(width_, height_); }

    bool isPlayer() const { return hasPlayer_; }
    bool empty() const { return numLayers_ == 0; }

    void drawFull(const Position& dstPos, unsigned color = 0xFFFFFFFF) override { draw(dstPos, color); }
    void draw(Rect dstArea, Rect srcArea, unsigned color = 0xFFFFFFFF) override
    {
        drawRect(dstArea, srcArea, color, 0);
    }
    void draw(DrawPoint drawPt, unsigned color = 0xFFFFFFFF, unsigned player_color = 0)
    {
        drawPercent(drawPt, 100, color, player_color);
    }
    void drawForPlayer(DrawPoint drawPt, unsigned player_color) { draw(drawPt, 0xFFFFFFFF, player_color); }
    /// Draw only percent% of the height of the image, counting from the bottom of the image
    void drawPercent(DrawPoint drawPt, unsigned percent, unsigned color = 0xFFFFFFFF, unsigned player_color = 0);

    void add(libsiedler2::baseArchivItem_Bitmap* bmp);
    void add(std::unique_ptr<libsiedler2::baseArchivItem_Bitmap> bmp);
    void add(libsiedler2::ArchivItem_Bitmap_Player* bmp, int nyOffset = 0);
    void addShadow(libsiedler2::baseArchivItem_Bitmap* bmp);
};
