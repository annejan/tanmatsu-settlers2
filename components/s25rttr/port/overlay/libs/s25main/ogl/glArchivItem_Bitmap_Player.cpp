// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: draws into rd_screen, without OpenGL.

#include "glArchivItem_Bitmap_Player.h"
#include "Point.h"
#include "rd_sprites.h"

void glArchivItem_Bitmap_Player::clear()
{
    dropSprite();
    ArchivItem_Bitmap_Player::clear();
}

int glArchivItem_Bitmap_Player::load(uint16_t width, const std::vector<uint8_t>& image,
                                     const std::vector<uint16_t>& starts, bool absoluteStarts,
                                     const libsiedler2::ArchivItem_Palette* palette)
{
    const int ec = ArchivItem_Bitmap_Player::load(width, image, starts, absoluteStarts, palette);
    if(!ec)
        pack();
    return ec;
}

uint8_t* glArchivItem_Bitmap_Player::createPlayerPixels()
{
    tex_pdata = libsiedler2::PixelBufferPaletted(getWidth(), getHeight(), TRANSPARENT_PLAYER_CLR_IDX);
    return tex_pdata.getPixelPtr();
}

void glArchivItem_Bitmap_Player::drawFull(const Rect& destArea, unsigned color, unsigned player_color)
{
    draw(destArea, Rect(Position::all(0), getSize()), color, player_color);
}

void glArchivItem_Bitmap_Player::drawFull(const DrawPoint& dst, unsigned color, unsigned player_color)
{
    drawFull(Rect(dst, getSize()), color, player_color);
}

void glArchivItem_Bitmap_Player::drawFull(const Position& dstPos, unsigned color)
{
    drawFull(dstPos, color, COLOR_WHITE);
}

void glArchivItem_Bitmap_Player::drawForPlayer(const DrawPoint& dst, unsigned playerColor)
{
    drawFull(dst, COLOR_WHITE, playerColor);
}

void glArchivItem_Bitmap_Player::draw(Rect dstArea, Rect srcArea, unsigned color /*= COLOR_WHITE*/)
{
    draw(dstArea, srcArea, color, COLOR_WHITE);
}

void glArchivItem_Bitmap_Player::draw(Rect dstArea, Rect srcArea, unsigned color /*= COLOR_WHITE*/,
                                      unsigned player_color /*= COLOR_WHITE*/)
{
    if(!getTextureNoCreate() || !rd_screen.px)
        return;
    const rd_sprite* sprite = getSprite();
    if(!sprite)
        return;
    dstArea.move(-getOrigin());
    drawSprite(*sprite, getPaletteNumber(), getSize(), toRdRect(dstArea), toRdRect(srcArea), color, player_color);
}
