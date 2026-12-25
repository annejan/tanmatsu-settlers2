// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: draws into rd_screen, without OpenGL.

#include "glArchivItem_Bitmap.h"
#include "Point.h"
#include "rd_sprites.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include <algorithm>

glArchivItem_Bitmap::glArchivItem_Bitmap() = default;

glArchivItem_Bitmap::glArchivItem_Bitmap(const glArchivItem_Bitmap& item)
    : ArchivItem_BitmapBase(item), baseArchivItem_Bitmap(item), glArchivItem_BitmapBase(item)
{}

void glArchivItem_Bitmap::clear()
{
    dropSprite();
    libsiedler2::ArchivItem_BitmapBase::clear();
}

/**
 *  Zeichnet die Textur.
 */
void glArchivItem_Bitmap::draw(Rect dstArea, Rect srcArea, unsigned color /*= COLOR_WHITE*/)
{
    drawLit(dstArea, srcArea, color, 1);
}

void glArchivItem_Bitmap::drawLit(Rect dstArea, const Rect& srcArea, unsigned color, int light)
{
    if(!getTextureNoCreate() || !rd_screen.px)
        return;
    dstArea.move(-getOrigin());
    const rd_rect dst = toRdRect(dstArea), src = toRdRect(srcArea);

    if(getPixelData().empty())
    {
        drawSprite(*getSprite(), getPaletteNumber(), getSize(), dst, src, color, COLOR_WHITE,
                   getBobType() == libsiedler2::BobType::BitmapShadow, light);
        return;
    }
    rd_image img = {getPixelData().data(), getWidth(), getHeight(), 4, -1, isSmooth()};
    const uint16_t* pal = nullptr;
    if(getFormat() == libsiedler2::TextureFormat::Paletted)
    {
        const libsiedler2::ArchivItem_Palette* palette = getPalette();
        img.bytes = 1;
        img.key = palette && palette->hasTransparency() ? palette->getTransparentIdx() : -1;
        pal = rd_tint(getPaletteNumber(), color, light);
    }
    rd_image_draw(&rd_screen, &img, dst, src, pal, color, light);
}

void glArchivItem_Bitmap::drawFull(const Rect& destArea, unsigned color)
{
    draw(destArea, Rect(Position(0, 0), getSize()), color);
}

void glArchivItem_Bitmap::drawFull(const DrawPoint& dstPos, unsigned color)
{
    drawFull(Rect(dstPos, getSize()), color);
}

void glArchivItem_Bitmap::drawPart(const Rect& destArea, const DrawPoint& offset, unsigned color)
{
    draw(destArea, Rect(offset, destArea.getSize()), color);
}

void glArchivItem_Bitmap::drawPart(const Rect& destArea, const DrawPoint& offset, unsigned color, int light)
{
    drawLit(destArea, Rect(offset, destArea.getSize()), color, light);
}

void glArchivItem_Bitmap::drawPart(const Rect& destArea, unsigned color /*= COLOR_WHITE*/)
{
    drawPart(destArea, DrawPoint::all(0), color);
}

void glArchivItem_Bitmap::drawPercent(const DrawPoint& dstPos, unsigned percent, unsigned color /*= COLOR_WHITE*/)
{
    RTTR_Assert(percent <= 100);
    if(percent == 0u)
        return;
    unsigned drawnHeight = getHeight() * std::min(100u, percent) / 100;
    DrawPoint offset(0, getHeight() - drawnHeight);
    drawPart(Rect(dstPos + offset, getWidth(), drawnHeight), offset, color);
}
