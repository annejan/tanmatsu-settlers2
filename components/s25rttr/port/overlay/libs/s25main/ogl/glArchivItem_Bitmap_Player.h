// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: draws into rd_screen, without OpenGL.

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "glArchivItem_BitmapBase.h"
#include "libsiedler2/ArchivItem_Bitmap_Player.h"
#include "s25util/colors.h"

/// Klasse für GL-Player-Bitmaps.
class glArchivItem_Bitmap_Player : public libsiedler2::ArchivItem_Bitmap_Player, public glArchivItem_BitmapBase
{
public:
    glArchivItem_Bitmap_Player() = default;
    glArchivItem_Bitmap_Player(const glArchivItem_Bitmap_Player& item)
        : ArchivItem_BitmapBase(item), ArchivItem_Bitmap_Player(item), glArchivItem_BitmapBase(item)
    {}
    RTTR_CLONEABLE(glArchivItem_Bitmap_Player)

    /// Draw the texture in the given rect, stretching if required
    /// equivalent to draw(destArea, {0, 0, 0, 0}, color)
    void drawFull(const Rect& destArea, unsigned color, unsigned player_color = COLOR_WHITE);
    /// Draw the texture to the given position with full size
    /// equivalent to draw({dst, 0, 0}, {0, 0, 0, 0}, color, player_color)
    void drawFull(const DrawPoint& dst, unsigned color, unsigned player_color);
    virtual void drawFull(const Position& dstPos, unsigned color = COLOR_WHITE) override;
    /// Draw in player colors
    void drawForPlayer(const DrawPoint& dst, unsigned playerColor);
    void draw(Rect dstArea, Rect srcArea, unsigned color = COLOR_WHITE) override;

    /// Becomes a run-length sprite as soon as it is loaded
    int load(uint16_t width, const std::vector<uint8_t>& image, const std::vector<uint16_t>& starts,
             bool absoluteStarts, const libsiedler2::ArchivItem_Palette* palette) override;
    using ArchivItem_Bitmap_Player::load;
    void clear() override;
    void getVisibleArea(int& vx, int& vy, unsigned& vw, unsigned& vh) const override
    {
        ArchivItem_Bitmap_Player::getVisibleArea(vx, vy, vw, vh);
    }

protected:
    void draw(Rect dstArea, Rect srcArea, unsigned color = COLOR_WHITE, unsigned player_color = COLOR_WHITE);
    const uint8_t* getPlayerPixels() const override { return tex_pdata.getPixelPtr(); }
    uint8_t* createPlayerPixels() override;
    void dropPlayerPixels() override { tex_pdata = libsiedler2::PixelBufferPaletted(); }
};
