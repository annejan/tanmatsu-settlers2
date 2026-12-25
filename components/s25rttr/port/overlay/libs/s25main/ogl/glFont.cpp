// Copyright (C) 2005 - 2021 Settlers Freaks (sf-team at siedler25.org)
//
// SPDX-License-Identifier: GPL-2.0-or-later
//
// Changed for the Tanmatsu port: each glyph is a run-length sprite, there is no atlas.

#include "glFont.h"
#include "FontStyle.h"
#include "glArchivItem_Bitmap_Player.h"
#include "helpers/containerUtils.h"
#include "libsiedler2/ArchivItem_Font.h"
#include "s25util/utf8.h"
#include <boost/nowide/detail/utf.hpp>
#include <algorithm>
#include <vector>

namespace utf = boost::nowide::detail::utf;
using utf8 = utf::utf_traits<char>;

//////////////////////////////////////////////////////////////////////////

namespace {
bool isOutlineBlack(const rd_sprite& sprite, const rd_palette& palette)
{
    std::vector<uint8_t> pixels(size_t(sprite.x + sprite.w) * (sprite.y + sprite.h));
    if(pixels.empty())
        return true;
    // Whatever the runs do not write stays at the first number that is black
    unsigned black = 0;
    while(black < 255 && palette.px[black] != 0)
        ++black;
    std::fill(pixels.begin(), pixels.end(), black);
    rd_sprite_unpack(&sprite, pixels.data(), nullptr, sprite.x + sprite.w, 0);
    return std::all_of(pixels.begin(), pixels.end(), [&palette](uint8_t c) { return palette.px[c] == 0; });
}
} // namespace

glFont::glFont(const libsiedler2::ArchivItem_Font& font)
    : maxCharSize(font.getDx(), font.getDy()), asciiMapping{}, placeHolder{}
{
    const auto getGlyph = [&font](unsigned i) {
        // Only its runs are made, if that did not happen yet
        return dynamic_cast<glArchivItem_Bitmap_Player*>(const_cast<libsiedler2::ArchivItem*>(font[i]));
    };
    const auto numWords = [](const rd_sprite* sprite) {
        return (rd_sprite_bytes(sprite) + sizeof(uintptr_t) - 1) / sizeof(uintptr_t);
    };

    // The glyphs in one block: the archive can go
    size_t total = 0;
    for(unsigned i = 0; i < font.size(); ++i)
    {
        auto* glyph = getGlyph(i);
        if(!glyph || !glyph->getSprite())
            continue;
        total += numWords(glyph->getSprite());
        palette_ = glyph->getPaletteNumber();
    }
    if(total == 0)
        return;
    glyphs_.resize(total);

    size_t at = 0;
    for(unsigned i = 0; i < font.size(); ++i)
    {
        auto* glyph = getGlyph(i);
        if(!glyph || !glyph->getSprite())
            continue;
        CharInfo ci{};
        ci.sprite = rd_sprite_copy_to(glyph->getSprite(), &glyphs_[at]);
        ci.width = std::min<unsigned short>(maxCharSize.x + 2, glyph->getWidth());
        at += numWords(glyph->getSprite());
        addCharInfo(i, ci);
        blackOutline_ = blackOutline_ && isOutlineBlack(*ci.sprite, *rd_palette_get(palette_));
    }

    // Set the placeholder for non-existent glyphs. Use '?' (should always be possible)
    if(charExist(0xFFFD))
        placeHolder = getCharInfo(0xFFFD);
    else if(charExist('?'))
        placeHolder = getCharInfo('?');
    else
        throw std::runtime_error("Cannot find '?' glyph in font. What shall I use as fallback?");
}

bool glFont::charExist(char32_t c) const
{
    if(c < asciiMapping.size())
        return asciiMapping[c].first;
    return helpers::contains(utf8_mapping, c);
}

const glFont::CharInfo& glFont::getCharInfo(char32_t c) const
{
    if(c < asciiMapping.size())
    {
        if(asciiMapping[c].first)
            return asciiMapping[c].second;
    } else
    {
        auto it = utf8_mapping.find(c);
        if(it != utf8_mapping.end())
            return it->second;
    }
    return placeHolder;
}

void glFont::addCharInfo(char32_t c, const CharInfo& info)
{
    if(c < asciiMapping.size())
        asciiMapping[c] = std::make_pair(true, info);
    else
        utf8_mapping[c] = info;
}

/**
 *  Zeichnet einen Text.
 *
 *  @param[in] x      X-Koordinate
 *  @param[in] y      Y-Koordinate
 *  @param[in] text   Der Text
 *  @param[in] format Format des Textes (verodern)
 *                      @p FontStyle::LEFT    - Text links ( standard )
 *                      @p FontStyle::CENTER  - Text mittig
 *                      @p FontStyle::RIGHT   - Text rechts
 *                      @p FontStyle::TOP     - Text oben ( standard )
 *                      @p FontStyle::VCENTER - Text vertikal zentriert
 *                      @p FontStyle::BOTTOM  - Text unten
 *  @param[in] color    Farbe des Textes
 *  @param[in] maxWidth maximale Länge
 *  @param     end      Suffix for displaying a truncation of the text (...)
 */
void glFont::draw(DrawPoint pos, const std::string& text, FontStyle format, unsigned color, unsigned short maxWidth,
                  const std::string& end) const
{
    RTTR_Assert(s25util::isValidUTF8(text));

    unsigned maxNumChars;
    unsigned short textWidth;
    bool drawEnd;
    if(maxWidth == 0xFFFF)
    {
        maxNumChars = text.size();
        textWidth = getWidth(text);
        drawEnd = false;
    } else
    {
        RTTR_Assert(s25util::isValidUTF8(end));
        textWidth = getWidth(text, maxWidth, &maxNumChars);
        if(!end.empty() && maxNumChars < text.size())
        {
            unsigned short endWidth = getWidth(end);

            // If "end" does not fit, draw nothing
            if(textWidth < endWidth)
                return;

            // Wieviele Buchstaben gehen in den "Rest" (ohne "end")
            textWidth = getWidth(text, textWidth - endWidth, &maxNumChars) + endWidth;
            drawEnd = true;
        } else
            drawEnd = false;
    }

    if(maxNumChars == 0)
        return;
    const auto itEnd = text.cbegin() + maxNumChars;

    // Vertical alignment (assumes 1 line only!)
    if(format.is(FontStyle::BOTTOM))
        pos.y -= maxCharSize.y;
    else if(format.is(FontStyle::VCENTER))
        pos.y -= maxCharSize.y / 2;
    // Horizontal alignment
    if(format.is(FontStyle::RIGHT))
        pos.x -= textWidth;
    else if(format.is(FontStyle::CENTER))
        pos.x -= textWidth / 2;

    // Lines outside of the picture or the visible part of the map
    const int top = pos.y + rd_screen.oy;
    if(!rd_screen.px || top >= rd_screen.cy1 || top + static_cast<int>(maxCharSize.y) <= rd_screen.cy0)
        return;

    const unsigned alpha = getAlpha(color);
    const uint16_t* const outline =
      format.is(FontStyle::NO_OUTLINE) ? nullptr : rd_tint(palette_, blackOutline_ ? COLOR_WHITE : color, 1);
    const uint16_t* const fill = rd_shades(color);
    const auto drawChar = [&](char32_t curChar) {
        const CharInfo& ci = getCharInfo(curChar);
        if(const rd_sprite* s = ci.sprite)
        {
            const int rows = static_cast<int>(maxCharSize.y) - s->y;
            if(alpha == 0xFF)
                rd_sprite_draw(&rd_screen, s, pos.x + s->x, pos.y + s->y, 0, rows, outline, fill);
            else
                rd_sprite_alpha(&rd_screen, s, pos.x + s->x, pos.y + s->y, 0, rows, outline, fill, alpha);
        }
        pos.x += ci.width;
    };

    for(auto it = text.begin(); it != itEnd;)
        drawChar(utf8::decode(it, itEnd));
    if(drawEnd)
    {
        for(auto it = end.begin(); it != end.end();)
            drawChar(utf8::decode(it, end.end()));
    }
}

template<bool T_limitWidth>
unsigned glFont::getWidthInternal(const std::string::const_iterator& begin, const std::string::const_iterator& end,
                                  unsigned maxWidth, unsigned* maxNumChars) const
{
    unsigned curLen = 0;
    for(auto it = begin; it != end;)
    {
        const auto itCurChar = it;
        const utf::code_point curChar = utf8::decode(it, end);
        const unsigned cw = charWidth(curChar);
        // If we limit the width and the text will be longer, stop before it
        // Do not stop if this is the first char
        if(T_limitWidth && curLen != 0 && curLen + cw > maxWidth)
        {
            *maxNumChars = static_cast<unsigned>(std::distance(begin, itCurChar));
            return curLen;
        }
        curLen += cw;
    }

    if(T_limitWidth)
        *maxNumChars = static_cast<unsigned>(std::distance(begin, end));
    return curLen;
}

unsigned glFont::getWidth(const std::string& text) const
{
    return getWidthInternal<false>(text.begin(), text.end(), 0, nullptr);
}

unsigned glFont::getWidth(const std::string& text, unsigned maxWidth, unsigned* maxNumChars) const
{
    return getWidthInternal<true>(text.begin(), text.end(), maxWidth, maxNumChars);
}

Rect glFont::getBounds(DrawPoint pos, const std::string& text, FontStyle format) const
{
    if(text.empty())
        return Rect(Position(pos), 0, 0);
    unsigned width = getWidth(text);
    unsigned numLines = static_cast<unsigned>(std::count(text.begin(), text.end(), '\n')) + 1;
    Rect result(Position(pos), width, numLines * getHeight());
    Position offset(0, 0);
    if(format.is(FontStyle::RIGHT))
        offset.x = width;
    else if(format.is(FontStyle::CENTER))
        offset.x = width / 2;
    if(format.is(FontStyle::BOTTOM))
        offset.y = getHeight();
    else if(format.is(FontStyle::VCENTER))
        offset.y = getHeight() / 2;
    result.move(-offset);
    return result;
}

std::vector<std::string> glFont::WrapInfo::createSingleStrings(const std::string& text) const
{
    std::vector<std::string> destStrings;
    destStrings.reserve(lines.size());
    for(const auto& line : lines)
        destStrings.emplace_back(text.substr(line.start, line.len));
    return destStrings;
}

/**
 *  Gibt Infos, über die Unterbrechungspunkte in einem Text
 *
 *  @param[in]     text            Text, der auf Zeilen verteilt werden soll
 *  @param[in]     primary_width   Maximale Breite der ersten Zeile
 *  @param[in]     secondary_width Maximale Breite der weiteren Zeilen
 */
glFont::WrapInfo glFont::getWrapInfo(const std::string& text, const unsigned short primary_width,
                                     const unsigned short secondary_width) const
{
    RTTR_Assert(s25util::isValidUTF8(text)); // Can only handle UTF-8 strings!

    // Current line width
    unsigned lineWidth = 0;
    // Width of current word
    unsigned wordWidth = 0;
    unsigned curMaxLineWidth = primary_width;

    WrapInfo wi;

    auto it = text.begin();
    const auto itEnd = text.end();
    auto itWordStart = it;
    auto itLineStart = it;

    const unsigned spaceWidth = charWidth(' ');

    const auto makeLineRange = [&text, &itLineStart](const auto& itLineEnd) {
        return WrapInfo::LineRange{static_cast<unsigned>(itLineStart - text.begin()),
                                   static_cast<unsigned>(itLineEnd - itLineStart)};
    };

    while(true)
    {
        // Save iterator to current char as we might want to break BEFORE it
        const auto itCurChar = it;
        const utf::code_point curChar = (it != itEnd) ? utf8::decode(it, itEnd) : 0;
        // Word ended
        if(curChar == 0 || curChar == '\n' || curChar == ' ')
        {
            // Is the current word to long for the current line
            if(wordWidth + lineWidth > curMaxLineWidth)
            {
                // Word does not fit -> Start new line

                // Can we fit the word in one line?
                if(wordWidth <= secondary_width)
                {
                    // Break before word
                    wi.lines.emplace_back(makeLineRange(itWordStart));
                    // New line starts at index of word start
                    itLineStart = itWordStart;
                    lineWidth = 0;
                } else
                {
                    // Word does not even fit on one line -> Put as many letters in one line as possible
                    for(auto itWord = itWordStart; itWord != itCurChar;)
                    {
                        const auto itPotentialBreak = itWord;
                        const utf::code_point letterWidth = charWidth(utf8::decode(itWord, itEnd));

                        // Can we fit the letter onto current line?
                        if(lineWidth + letterWidth <= curMaxLineWidth)
                            lineWidth += letterWidth; // Add it
                        else
                        {
                            // Create new line at this letter
                            wi.lines.emplace_back(makeLineRange(itPotentialBreak));
                            // New line starts at index of word start
                            itLineStart = itPotentialBreak;
                            lineWidth = letterWidth;
                        }
                    }

                    // Restart word
                    wordWidth = 0;
                }
                curMaxLineWidth = secondary_width;
            }
            if(curChar == 0)
            {
                wi.lines.emplace_back(makeLineRange(itCurChar));
                break;
            } else if(curChar == ' ')
            {
                // Set up this line if we are going to continue it (not at line break or text end)
                // Line contains word and whitespace
                lineWidth += wordWidth + spaceWidth;
                wordWidth = 0;
                itWordStart = it;
            } else
            {
                // If line break add new line (after all the word-breaking above)
                wi.lines.emplace_back(makeLineRange(itCurChar));
                itLineStart = itWordStart = it;
                wordWidth = lineWidth = 0;
            }
        } else
        {
            // Some char -> Add its width
            wordWidth += charWidth(curChar);
        }
    }
    for(auto& line : wi.lines)
    {
        while(line.len > 0 && text[line.start + line.len - 1] == ' ')
            --line.len;
    }
    return wi;
}
