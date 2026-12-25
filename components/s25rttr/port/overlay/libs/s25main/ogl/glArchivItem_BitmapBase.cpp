// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: holds a run-length sprite in place of an OpenGL texture.

#include "glArchivItem_BitmapBase.h"
#include "Loader.h"
#include "libsiedler2/Archiv.h"
#include "libsiedler2/ArchivItem_Palette.h"
#include "libsiedler2/ColorBGRA.h"
#include <map>

glArchivItem_BitmapBase::glArchivItem_BitmapBase(const glArchivItem_BitmapBase& item)
    : ArchivItem_BitmapBase(item), sprite_(item.sprite_ ? rd_sprite_copy(item.sprite_) : nullptr),
      palette_(item.palette_), smooth_(item.smooth_), exact_(item.exact_)
{}

glArchivItem_BitmapBase::~glArchivItem_BitmapBase()
{
    dropSprite();
}

void glArchivItem_BitmapBase::deleteTexture()
{
    // Without pixels the runs are all there is
    if(!getPixelData().empty())
        dropSprite();
}

void glArchivItem_BitmapBase::dropSprite()
{
    rd_sprite_free(sprite_);
    sprite_ = nullptr;
    palette_ = NO_PALETTE;
}

unsigned glArchivItem_BitmapBase::getPaletteNumber()
{
    if(palette_ == NO_PALETTE)
    {
        const libsiedler2::ArchivItem_Palette* palette = getPalette();
        if(!palette)
            palette = LOADER.getPaletteN("pal5");
        if(palette)
            palette_ = rd_palette_add(&(*palette)[0].r);
    }
    return palette_;
}

const rd_sprite* glArchivItem_BitmapBase::getSprite()
{
    if(sprite_)
        return sprite_;
    const bool shadow = getBobType() == libsiedler2::BobType::BitmapShadow;
    if(getFormat() == libsiedler2::TextureFormat::Paletted)
    {
        const libsiedler2::ArchivItem_Palette* palette = getPalette();
        const int key = palette && palette->hasTransparency() ? palette->getTransparentIdx() : -1;
        getPaletteNumber();
        sprite_ = rd_sprite_pack(getPixelData().data(), getPlayerPixels(), getWidth(), getHeight(), key, shadow);
        return sprite_;
    }

    // A few new icons and figures are 32-bit pictures: give them a palette of their own. Number 0 is transparent
    exact_ = true;
    std::map<uint32_t, uint8_t> numbers;
    std::vector<uint8_t> rgb(768), pixels(size_t(getWidth()) * getHeight());
    for(size_t i = 0; i < pixels.size(); ++i)
    {
        const libsiedler2::ColorBGRA color(&getPixelData()[i * 4]);
        if(color.getAlpha() == 0)
            continue;
        exact_ = exact_ && color.getAlpha() == 0xFF;
        const uint32_t value = color.asValue() | 0xFF000000u;
        auto it = numbers.find(value);
        if(it == numbers.end())
        {
            const auto distance = [&](unsigned n) {
                const int r = rgb[n * 3] - color.getRed(), g = rgb[n * 3 + 1] - color.getGreen(),
                          b = rgb[n * 3 + 2] - color.getBlue();
                return r * r + g * g + b * b;
            };
            unsigned n = numbers.size() + 1;
            if(n > 255)
            {
                exact_ = false;
                n = 1;
                for(unsigned j = 2; j < 256; ++j)
                {
                    if(distance(j) < distance(n))
                        n = j;
                }
            } else
            {
                rgb[n * 3] = color.getRed();
                rgb[n * 3 + 1] = color.getGreen();
                rgb[n * 3 + 2] = color.getBlue();
                it = numbers.emplace(value, static_cast<uint8_t>(n)).first;
            }
            pixels[i] = static_cast<uint8_t>(n);
        } else
            pixels[i] = it->second;
    }
    palette_ = rd_palette_add(rgb.data());
    sprite_ = rd_sprite_pack(pixels.data(), getPlayerPixels(), getWidth(), getHeight(), 0, shadow);
    return sprite_;
}

void glArchivItem_BitmapBase::pack()
{
    if(getSprite())
        dropPixels();
}

void glArchivItem_BitmapBase::dropPixels()
{
    if(!sprite_ || (getFormat() != libsiedler2::TextureFormat::Paletted && !exact_))
        return;
    std::vector<uint8_t>().swap(getPixelData());
    dropPlayerPixels();
}

void glArchivItem_BitmapBase::unpack()
{
    if(!sprite_ || !getPixelData().empty() || getFormat() != libsiedler2::TextureFormat::Paletted)
        return;
    const libsiedler2::ArchivItem_Palette* palette = getPalette();
    getPixelData().assign(size_t(getWidth()) * getHeight(), palette ? palette->getTransparentIdx() : 0);
    uint8_t shadowIdx = 0;
    if(palette)
        shadowIdx = palette->lookupOrDef(libsiedler2::ColorRGB(255, 255, 255));
    rd_sprite_unpack(sprite_, getPixelData().data(), createPlayerPixels(), getWidth(), shadowIdx);
}

void packBitmaps(libsiedler2::Archiv& archive)
{
    for(unsigned i = 0; i < archive.size(); ++i)
    {
        libsiedler2::ArchivItem* item = archive[i];
        if(!item)
            continue;
        const auto type = item->getBobType();
        if(type == libsiedler2::BobType::BitmapPlayer || type == libsiedler2::BobType::BitmapRLE
           || type == libsiedler2::BobType::BitmapShadow)
        {
            if(auto* bmp = dynamic_cast<glArchivItem_BitmapBase*>(item))
                bmp->pack();
        } else if(auto* sub = dynamic_cast<libsiedler2::Archiv*>(item))
            packBitmaps(*sub);
    }
}
