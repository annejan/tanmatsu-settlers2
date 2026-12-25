// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: holds a run-length sprite in place of an OpenGL texture.

#pragma once

#include "DrawPoint.h"
#include "ITexture.h"
#include "rd2d.h"
#include "libsiedler2/ArchivItem_BitmapBase.h"

class glArchivItem_BitmapBase : public virtual libsiedler2::ArchivItem_BitmapBase, public ITexture //-V690
{
public:
    glArchivItem_BitmapBase() = default;
    glArchivItem_BitmapBase(const glArchivItem_BitmapBase& item);
    ~glArchivItem_BitmapBase() override;

    /// Not 0 when there is something to draw
    unsigned getTexture() { return getTextureNoCreate(); }
    unsigned getTextureNoCreate() const { return getWidth() && getHeight() ? 1 : 0; }
    /// Call after changing pixels: forgets what was made from the old ones
    void deleteTexture();
    /// Whether scaled drawing takes the nearest pixel (true, the default) or a mix (false)
    virtual void setInterpolateTexture(bool interpolate) { smooth_ = !interpolate; }

    /// Return the "Null point"
    DrawPoint getOrigin() const override { return DrawPoint(nx_, ny_); }
    Extent getSize() const override { return Extent(getWidth(), getHeight()); }
    Extent getTexSize() const { return getSize(); }

    /// The bitmap as runs, made at the first call. nullptr only without memory
    const rd_sprite* getSprite();
    /// Number of the palette for the runs or pixels, see rd_tint
    unsigned getPaletteNumber();
    /// Make the runs and free the pixels
    void pack();
    /// Get the pixels of a packed bitmap back, for code that reads them. The runs stay
    void unpack();
    /// Free the pixels if there are runs
    void dropPixels();

protected:
    /// The player colors, one byte a pixel, or nullptr
    virtual const uint8_t* getPlayerPixels() const { return nullptr; }
    virtual uint8_t* createPlayerPixels() { return nullptr; }
    virtual void dropPlayerPixels() {}

    void dropSprite();
    bool isSmooth() const { return smooth_; }

private:
    static constexpr uint8_t NO_PALETTE = RD_PALETTES;

    rd_sprite* sprite_ = nullptr;
    uint8_t palette_ = NO_PALETTE;
    bool smooth_ = false;
    /// The runs of a 32-bit bitmap show it without loss
    bool exact_ = false;
};

namespace libsiedler2 {
class Archiv;
}
/// Packs the player, RLE and shadow bitmaps of an archive. Most were packed when they were loaded; this gets those
/// that came from other file types
void packBitmaps(libsiedler2::Archiv& archive);
