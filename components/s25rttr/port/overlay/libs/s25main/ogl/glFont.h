// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: each glyph is a run-length sprite, there is no atlas.

#pragma once

#include "DrawPoint.h"
#include "Rect.h"
#include "ogl/FontStyle.h"
#include "ogl/glArchivItem_Bitmap.h"
#include "rd2d.h"
#include "s25util/colors.h"
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace libsiedler2 {
class ArchivItem_Font;
}

class glFont
{
public:
    glFont(const libsiedler2::ArchivItem_Font&);
    // The glyphs' addresses stay the same when moved, but not in a copy
    glFont(glFont&&) = default;
    glFont& operator=(glFont&&) = default;

    /// Draw the the text at the given position with format (alignment) and color.
    /// If maxWidth is given then the text length will be at most maxWidth. If the text is shortened then end is
    /// appended (included in maxWidth)
    void draw(DrawPoint pos, const std::string& text, FontStyle format, unsigned color = COLOR_WHITE,
              unsigned short maxWidth = 0xFFFF, const std::string& end = "...") const;

    /// Return the width of the drawn text. If maxWidth is given then the width will be <= maxWidth and maxNumChars will
    /// be set to the maximum number of chars (not glyphs!) that fit into the width
    unsigned getWidth(const std::string& text) const;
    unsigned getWidth(const std::string& text, unsigned maxWidth, unsigned* maxNumChars) const;
    /// Return height of each line of text
    unsigned short getHeight() const { return maxCharSize.y + 1; }
    unsigned getDx() const { return maxCharSize.x; }

    /// Return the bounds of the text when draw at the specified position with the specified format
    Rect getBounds(DrawPoint pos, const std::string& text, FontStyle format) const;

    /// Gibt Infos, über die Unterbrechungspunkte in einem Text
    class WrapInfo
    {
    public:
        struct LineRange
        {
            unsigned start, len;
        };

        /// Create an array of strings by breaking the given string at the contained line range information
        std::vector<std::string> createSingleStrings(const std::string& text) const;

        /// Information on each line detected
        std::vector<LineRange> lines;
    };

    /// Gibt Infos, über die Unterbrechungspunkte in einem Text, versucht Wörter nicht zu trennen, tut dies aber, falls
    /// es unumgänglich ist (Wort länger als die Zeile)
    WrapInfo getWrapInfo(const std::string& text, unsigned short primary_width, unsigned short secondary_width) const;

    /// prüft ob ein Buchstabe existiert.
    bool charExist(char32_t c) const;
    /// liefert die Breite eines Zeichens
    unsigned charWidth(char32_t c) const { return getCharInfo(c).width; }

private:
    struct CharInfo
    {
        const rd_sprite* sprite;
        unsigned width;
    };

    void addCharInfo(char32_t c, const CharInfo& info);
    /// liefert das Char-Info eines Zeichens
    const CharInfo& getCharInfo(char32_t c) const;

    Extent maxCharSize; // How big each char is at most (aka dx,dy)
    /// The sprites of all glyphs
    std::vector<uintptr_t> glyphs_;
    unsigned palette_ = 0;
    /// The outline is black: it needs no colored copy of the palette
    bool blackOutline_ = true;

    /// Holds ascii chars only. As most chars are ascii this is faster then accessing the map
    std::array<std::pair<bool, CharInfo>, 256> asciiMapping;
    std::map<char32_t, CharInfo> utf8_mapping;
    CharInfo placeHolder; /// Placeholder if glyph is missing

    /// Get width of the sequence defined by the begin/end pair of iterators
    template<bool T_unlimitedWidth>
    unsigned getWidthInternal(const std::string::const_iterator& begin, const std::string::const_iterator& end,
                              unsigned maxWidth, unsigned* maxNumChars) const;
};
