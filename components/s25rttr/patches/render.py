# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""The software renderer (port/render, port/overlay/libs/s25main/ogl): sprites
are packed to runs while their archive loads and their pixels are freed, so the
few places that read pixels ask for them. The zoom is always 1: its keys, the
wheel and the button of the observation window are gone."""
import os


_ENGINE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "s25client")


def _between(rel, start, end):
    """The text of an upstream file from start up to end (not included)."""
    with open(os.path.join(_ENGINE, rel), encoding="utf-8") as f:
        text = f.read()
    a = text.index(start)
    return text[a:text.index(end, a)]


_LOADER = "libs/s25main/Loader.cpp"
_GAME = "libs/s25main/desktops/dskGameInterface.cpp"
_OBSERVE = "libs/s25main/ingameWindows/iwObservate.cpp"
_BORDER = "libs/s25main/customborderbuilder.cpp"

EDITS = [
    # Packing
    (_LOADER, "            entry.archive = archiveLoader_->load(resolvedFile, palette);\n",
     "            entry.archive = archiveLoader_->load(resolvedFile, palette);\n"
     "            packBitmaps(entry.archive);\n"),
    # The gateway's animation is made from the pixels of image 561
    (_LOADER, "            image->print(&buffer.front(), width, height, libsiedler2::TextureFormat::Paletted, palette, 0, 0, 0, 0,\n"
     "                         width, height);\n",
     "            image->unpack();\n"
     "            image->print(&buffer.front(), width, height, libsiedler2::TextureFormat::Paletted, palette, 0, 0, 0, 0,\n"
     "                         width, height);\n"
     "            image->dropPixels();\n"),
    # glFont has its own copy of the glyphs
    (_LOADER, "        fonts.emplace_back(*curFont);\n    }\n    return true;\n",
     "        fonts.emplace_back(*curFont);\n    }\n    files_.erase(ResourceId(\"fonts\"));\n    return true;\n"),
    (_LOADER, "       || !load(ResourceId(\"colors\")))\n        return false;\n",
     "       || !load(ResourceId(\"colors\")))\n        return false;\n"
     "    if(const auto* colors = getPaletteN(\"colors\"))\n    {\n"
     "        // The greys that a player color is multiplied with\n"
     "        const uint8_t greys[4] = {colors->get(128).r, colors->get(129).r, colors->get(130).r, colors->get(131).r};\n"
     "        rd_set_greys(greys);\n    }\n"),
    (_BORDER, "    RTTR_FOREACH_PT(ImgPos, bitmapRLE.getSize())\n",
     "    auto& bitmap = const_cast<glArchivItem_Bitmap&>(bitmapRLE);\n    bitmap.unpack();\n"
     "    RTTR_FOREACH_PT(ImgPos, bitmapRLE.getSize())\n"),
    (_BORDER, "        bdrBitmap.put(pt, bitmapRLE.getPixelClrIdx(pt.x, pt.y, &palette));\n",
     "        bdrBitmap.put(pt, bitmapRLE.getPixelClrIdx(pt.x, pt.y, &palette));\n    bitmap.dropPixels();\n"),
    ("external/libsiedler2/include/libsiedler2/ArchivItem_Bitmap_Player.h",
     "    int load(uint16_t width, const std::vector<uint8_t>& image,",
     "    virtual int load(uint16_t width, const std::vector<uint8_t>& image,"),

    # The screenshot comes from the picture
    ("libs/s25main/WindowManager.cpp",
     "    glReadPixels(0, 0, windowSize.width, windowSize.height, GL_BGRA, GL_UNSIGNED_BYTE, buffer.getPixelPtr());\n"
     "    flipVertical(buffer);\n",
     "    if(!rd_screen.px)\n        return;\n    rd_need(rd_screen.height);\n"
     "    for(int y = 0; y < windowSize.height; ++y)\n    {\n"
     "        for(int x = 0; x < windowSize.width; ++x)\n        {\n"
     "            const unsigned c = rd_screen.px[y * rd_screen.stride + x];\n"
     "            const unsigned r = c >> 11, g = c >> 5 & 63, b = c & 31;\n"
     "            buffer.set(x, y, libsiedler2::ColorBGRA(b << 3 | b >> 2, g << 2 | g >> 4, r << 3 | r >> 2, 0xFF));\n"
     "        }\n    }\n"),

    # Zoom
    (_GAME, _between(_GAME, "\nfloat getNextZoomLevel", "} // namespace\n"), ""),
    (_GAME, _between(_GAME, "\n    // Draw zoom level indicator icon", "}\n\nbool dskGameInterface::contextClick"), ""),
    (_GAME, _between(_GAME, "        case 26: // ctrl+z", "    }\n\n    return false;\n}\n\nbool dskGameInterface::msgWheelUp"), ""),
    (_GAME, _between(_GAME, "    wheelZoom(ZOOM", "    return true;"), ""),
    (_GAME, _between(_GAME, "    wheelZoom(-ZOOM", "    return true;"), ""),
    (_GAME, _between(_GAME, "void dskGameInterface::wheelZoom", "void dskGameInterface::onBuildingNote"), ""),
    ("libs/s25main/desktops/dskGameInterface.h", "    void wheelZoom(float step);\n", ""),
    (_OBSERVE, "    view->setZoomFactor(1.9f, false);\n", ""),
    (_OBSERVE, _between(_OBSERVE, "    // Lupe: 36", "    // Kamera (Folgen): 43"), ""),
    (_OBSERVE, _between(_OBSERVE, "        case 1:\n", "        case 2:\n"), ""),
    # Three buttons in the middle in place of four
    (_OBSERVE, "    btPos -= DrawPoint(btSize.x * 2, 50);\n", "    btPos -= DrawPoint(btSize.x * 5 / 2, 50);\n"),
    (_OBSERVE, "isScrolling(false), zoomLvl(0),", "isScrolling(false),"),
    ("libs/s25main/ingameWindows/iwObservate.h", "    unsigned zoomLvl;\n", ""),
]
