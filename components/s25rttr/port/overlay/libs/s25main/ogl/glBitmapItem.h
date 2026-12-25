// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: a layer of a glSmartBitmap, 12 bytes on the badge.

#pragma once

#include "rd2d.h"
#include <cstdint>

enum class glBitmapItemType : uint8_t
{
    Normal,
    PlayerBitmap,
    ShadowBitmap
};

struct glBitmapItem
{
    /// The visible part of the bitmap as runs. Belongs to the bitmap
    const rd_sprite* sprite = nullptr;
    /// The visible part's corner relative to the drawing point
    int16_t x = 0, y = 0;
    uint8_t palette = 0;
    glBitmapItemType type = glBitmapItemType::Normal;
    /// If this is true, the smart bitmap also deletes the bitmap
    bool isOwning = false;
};
