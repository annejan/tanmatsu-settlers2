// SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
// SPDX-License-Identifier: GPL-2.0-or-later
#include "rd_sprites.h"
#include "s25util/colors.h"
#include <algorithm>

void drawSprite(const rd_sprite& sprite, unsigned palette, Extent size, const rd_rect& dst, const rd_rect& src,
                unsigned color, unsigned playerColor, bool white, int light)
{
    const unsigned alpha = getAlpha(color);
    // One colour for all pixels. A shadow is drawn as any bitmap in black with alpha 0x40
    const bool solid = white || (color & 0xFFFFFF) == 0;
    if(alpha == 0)
        return;
    const uint16_t* pal = solid ? nullptr : rd_tint(palette, color, light);
    const uint16_t* shade = rd_shades(playerColor ? playerColor : color);

    if(dst.w != src.w || dst.h != src.h || src.x < 0 || src.y < 0 || src.x + src.w > static_cast<int>(size.x)
       || src.y + src.h > static_cast<int>(size.y))
    {
        rd_sprite_scaled(&rd_screen, &sprite, sprite.x, sprite.y, size.x, size.y, dst, src, pal, shade, alpha,
                         solid ? color : 0);
        return;
    }

    rd_target part = rd_screen;
    if(static_cast<unsigned>(src.w) != size.x)
    {
        part.cx0 = std::max(part.cx0, dst.x + part.ox);
        part.cx1 = std::min(part.cx1, dst.x + dst.w + part.ox);
    }
    const int x = dst.x - src.x + sprite.x, y = dst.y - src.y + sprite.y;
    const int row0 = src.y - sprite.y, row1 = src.y + src.h - sprite.y;
    if(solid)
        rd_sprite_solid(&part, &sprite, x, y, row0, row1, color);
    else if(alpha == 0xFF)
        rd_sprite_draw(&part, &sprite, x, y, row0, row1, pal, shade);
    else
        rd_sprite_alpha(&part, &sprite, x, y, row0, row1, pal, shade, alpha);
}
