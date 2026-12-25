# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: MIT
#
# Usage: python3 tools/mkicon.py metadata
# Draws the app icon: a small house on a green hill, with a flag and the road
# that leads to it. Original art. It needs Pillow.
import sys
from PIL import Image, ImageDraw

S = 512
INK = (46, 30, 20, 255)


def draw(small):
    """The picture at S x S. small: fewer parts, for 16 pixels"""
    tile = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(tile)
    # sky, and a hill that runs over the edges
    for y in range(S):
        f = y / S
        d.line((0, y, S, y), fill=(int(70 + 110 * f), int(150 + 70 * f), int(215 + 25 * f), 255))
    if not small:
        d.ellipse((230, 300, 720, 700), fill=(58, 122, 52, 255))
    d.ellipse((-160, 330, 610, 900), fill=(92, 168, 58, 255))
    # the road from the door to the lower edge
    if not small:
        d.polygon([(170, 408), (228, 408), (300, 512), (150, 512)], fill=(214, 184, 122, 255))

    # house: wall, door, window, roof
    w = 14 if small else 9
    d.rectangle((90, 262, 308, 416), fill=(244, 228, 196, 255), outline=INK, width=w)
    d.rectangle((166, 322, 232, 416), fill=(112, 66, 34, 255), outline=INK, width=0 if small else 7)
    if not small:
        d.rectangle((252, 306, 288, 344), fill=(80, 130, 170, 255), outline=INK, width=6)
        d.rectangle((110, 306, 146, 344), fill=(80, 130, 170, 255), outline=INK, width=6)
    roof = [(50, 274), (199, 128), (348, 274)]
    d.polygon(roof, fill=(204, 62, 38, 255))
    d.line(roof + roof[:2], fill=INK, width=w, joint="curve")

    # flag
    pole = 40 if small else 20
    d.rectangle((400 - pole // 2, 60, 400 + pole // 2, 424), fill=INK)
    flag = [(400, 62), (270, 62), (300, 114), (270, 166), (400, 166)]
    d.polygon(flag, fill=(250, 200, 40, 255))
    if not small:
        d.line(flag + flag[:1], fill=INK, width=9, joint="curve")

    # rounded corners
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((8, 8, S - 8, S - 8), radius=96, fill=255)
    out = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    out.paste(tile, (0, 0), mask)
    return out


for size in (16, 32, 64):
    draw(size == 16).resize((size, size), Image.LANCZOS).save(f"{sys.argv[1]}/icon{size}.png")
