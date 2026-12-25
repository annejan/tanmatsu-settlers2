#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Makes the archives with the free data of Return to the Roots for the card:

    tools/make-data.py [-o <folder>] [<RTTR folder>]

rttr.tgz has all that the engine opens except the music and the extra maps,
music.tgz has the music. Both have the top folder RTTR/ and go to
/sd/settlers2/, where the app unpacks them (port/platform/unpack.h). The
default source is the engine's submodule, which has no translations: a
languages/ folder is taken along if the source has one, for example from an
upstream build.

Upstream's pictures are 24 bits for each pixel, and the font has 27,000
glyphs for each size. Here the pictures get 8 bits (the full-screen ones also
the size of the screen), and the font has the glyphs below U+0180 (Latin). The
engine loads both like the originals.

The same input gives the same bytes: fixed order, times and owners. It needs
Pillow.
"""
import argparse
import gzip
import io
import os
import struct
import sys
import tarfile

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE, "..", "components", "s25rttr", "s25client", "data", "RTTR")
SCREEN = (800, 480)
MAX_GLYPH = 0x180
TIME = 1767225600  # 2026-01-01

# Nothing in the engine opens these
LEAVE_OUT = ("assets/base/fireworks/", "MAPS/", "MUSIC/")
# The start fails without a playlist, also when music.tgz is not there
PLAYLIST = "MUSIC/S2_Standard.pll"
FULL_SCREEN = ("assets/base/menu.bmp", "assets/base/splash.bmp")
SMALL = ("assets/base/logo.bmp", "assets/base/credits/")

# The engine makes this color transparent (libsiedler2::TRANSPARENT_COLOR)
TRANSPARENT = (0xFF, 0x00, 0x8F)
BOB_NONE, BOB_FONT, BOB_PLAYER = 0, 3, 4


def paletted(data, size):
    """A 24-bit BMP file as an 8-bit one, scaled to size if it is given"""
    image = Image.open(io.BytesIO(data)).convert("RGB")
    if size:
        image = image.resize(size, Image.LANCZOS)
    # The first step chooses the colors, only the second one spreads the errors
    colors = image.quantize(255, method=Image.MEDIANCUT, kmeans=4)
    colors = image.quantize(palette=colors, dither=Image.FLOYDSTEINBERG if size else Image.NONE)
    # Color 0 is the transparent one: without it the engine would take the first color of the picture
    # Only color 0 may be exactly that one: the engine prefers a later entry with the same value
    palette = list(TRANSPARENT)
    for index in range(255):
        color = (colors.getpalette()[index * 3:index * 3 + 3] or [0] * 3)
        palette += [color[0], color[1], color[2] - 1] if tuple(color) == TRANSPARENT else color
    pixels = bytes(0 if not size and rgb == TRANSPARENT else index + 1
                   for index, rgb in zip(colors.tobytes(), image_colors(image)))

    width, height = image.size
    pad = bytes(-width % 4)
    rows = b"".join(pixels[y * width:(y + 1) * width] + pad for y in reversed(range(height)))
    table = b"".join(struct.pack("<3Bx", *reversed(palette[i * 3:i * 3 + 3])) for i in range(256))
    offset = 14 + 40 + len(table)
    return (struct.pack("<2sIHHI", b"BM", offset + len(rows), 0, 0, offset)
            + struct.pack("<IiiHHIIiiII", 40, width, height, 1, 8, 0, len(rows), 2835, 2835, 256, 0)
            + table + rows)


def image_colors(image):
    raw = image.tobytes()
    return zip(raw[0::3], raw[1::3], raw[2::3])


def latin_fonts(data):
    """fonts.lst with the glyphs below MAX_GLYPH (libsiedler2: LoadLST.cpp and ArchivItem_Font.cpp)"""
    magic, count = struct.unpack_from("<HI", data)
    if magic != 0x4E20:
        sys.exit("fonts.lst is not a LST file")
    out = [data[:6]]
    pos = 6
    for _ in range(count):
        used, bob, dx, dy, chars, dx2, dy2 = struct.unpack_from("<HHBBIBB", data, pos)
        if (used, bob, dx, dy) != (1, BOB_FONT, 255, 255):
            sys.exit("fonts.lst has something else than Unicode fonts")
        pos += 12
        out.append(struct.pack("<HHBBIBB", used, bob, dx, dy, min(chars, MAX_GLYPH), dx2, dy2))
        for char in range(32, chars):
            start = pos
            bob, = struct.unpack_from("<H", data, pos)
            pos += 2
            if bob == BOB_PLAYER:
                pos += 18 + struct.unpack_from("<I", data, pos + 14)[0]
            elif bob != BOB_NONE:
                sys.exit(f"fonts.lst: unknown type {bob} at U+{char:04X}")
            if char == ord("?") and bob == BOB_NONE:
                sys.exit("fonts.lst has no question mark, which the engine shows for a missing glyph")
            if char < MAX_GLYPH:
                out.append(data[start:pos])
    if pos != len(data):
        sys.exit("fonts.lst: data after the last font")
    return b"".join(out)


def convert(name, data):
    if name == "assets/base/fonts.lst":
        return latin_fonts(data)
    if name in FULL_SCREEN:
        return paletted(data, SCREEN)
    if name.startswith(SMALL):
        return paletted(data, None)
    return data


def read_tree(source):
    files = {}
    for folder, folders, names in os.walk(source):
        folders[:] = [f for f in folders if not f.startswith(".")]
        for name in names:
            path = os.path.join(folder, name)
            if not name.startswith("."):
                with open(path, "rb") as f:
                    files[os.path.relpath(path, source).replace(os.sep, "/")] = f.read()
    return files


def write_archive(path, files):
    def info(name, kind, mode, size=0):
        entry = tarfile.TarInfo(name)
        entry.type, entry.mode, entry.size, entry.mtime = kind, mode, size, TIME
        return entry

    folders = {"RTTR"}
    for name in files:
        parts = ("RTTR/" + name).split("/")[:-1]
        folders.update("/".join(parts[:i]) for i in range(1, len(parts) + 1))
    with open(path, "wb") as raw, gzip.GzipFile("", "wb", 9, raw, 0) as packed, \
            tarfile.open(fileobj=packed, mode="w", format=tarfile.USTAR_FORMAT) as tar:
        for name in sorted(folders):
            tar.addfile(info(name, tarfile.DIRTYPE, 0o755))
        for name in sorted(files):
            tar.addfile(info("RTTR/" + name, tarfile.REGTYPE, 0o644, len(files[name])), io.BytesIO(files[name]))
    print(f"{path}: {os.path.getsize(path):,} bytes, {len(files)} files, "
          f"{sum(map(len, files.values())):,} bytes unpacked")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("-o", "--output", default=".", help="folder for the archives")
    parser.add_argument("source", nargs="?", default=SOURCE, help="folder RTTR with the original data")
    args = parser.parse_args()

    tree = read_tree(args.source)
    for name in ("assets/base/fonts.lst", "sound.scs", PLAYLIST):
        if name not in tree:
            sys.exit(f"{os.path.join(args.source, name)} is missing. Run: git submodule update --init (see the README)")
    os.makedirs(args.output, exist_ok=True)

    data = {}
    for name, content in sorted(tree.items()):
        if name.startswith(LEAVE_OUT) and name != PLAYLIST:
            continue
        data[name] = convert(name, content)
        if len(data[name]) != len(content):
            print(f"{name}: {len(content):,} -> {len(data[name]):,} bytes")
    write_archive(os.path.join(args.output, "rttr.tgz"), data)
    write_archive(os.path.join(args.output, "music.tgz"), {n: c for n, c in tree.items() if n.startswith("MUSIC/")})


if __name__ == "__main__":
    main()
