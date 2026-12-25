// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
//
// What the bitmap classes of ogl/ share: from the engine's rectangles and
// colours to the calls of rd2d.h.
#pragma once

#include "Rect.h"
#include "rd2d.h"

inline rd_rect toRdRect(const Rect& r)
{
    const Extent size = r.getSize();
    return {r.left, r.top, static_cast<int>(size.x), static_cast<int>(size.y)};
}

/// Draws the part src of a packed bitmap of the given size onto dst.
/// playerColor 0: the player's pixels get color, as the grey ones that they are.
/// white: every pixel is white before it gets color. The bitmaps of shadows are, and smoke is one of them.
void drawSprite(const rd_sprite& sprite, unsigned palette, Extent size, const rd_rect& dst, const rd_rect& src,
                unsigned color, unsigned playerColor, bool white = false, int light = 1);
