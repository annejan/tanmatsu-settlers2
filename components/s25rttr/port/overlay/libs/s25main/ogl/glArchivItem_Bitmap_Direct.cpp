// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: draws into rd_screen, without OpenGL.

#include "glArchivItem_Bitmap_Direct.h"
#include "libsiedler2/ColorBGRA.h"
#include <stdexcept>

glArchivItem_Bitmap_Direct::glArchivItem_Bitmap_Direct() : isUpdating_(false) {}

glArchivItem_Bitmap_Direct::glArchivItem_Bitmap_Direct(const glArchivItem_Bitmap_Direct& item)
    : ArchivItem_BitmapBase(item), baseArchivItem_Bitmap(item), glArchivItem_Bitmap(item), isUpdating_(false)
{}

void glArchivItem_Bitmap_Direct::beginUpdate()
{
    if(isUpdating_)
        throw std::logic_error("Already updating! Forgot an endUpdate?");
    isUpdating_ = true;
}

// Drawing reads the pixels themselves, so there is nothing to bring up to date
void glArchivItem_Bitmap_Direct::endUpdate()
{
    if(!isUpdating_)
        throw std::logic_error("Not updating! Forgot a beginUpdate?");
    isUpdating_ = false;
}

void glArchivItem_Bitmap_Direct::updatePixel(const DrawPoint& pos, const libsiedler2::ColorBGRA& clr)
{
    RTTR_Assert(isUpdating_);
    RTTR_Assert(pos.x >= 0 && pos.y >= 0);
    RTTR_Assert(static_cast<unsigned>(pos.x) < getSize().x && static_cast<unsigned>(pos.y) < getSize().y);
    setPixel(pos.x, pos.y, clr);
}
