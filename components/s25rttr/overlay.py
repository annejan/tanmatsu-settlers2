#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Anne Jan Brouwer
# SPDX-License-Identifier: GPL-2.0-or-later
"""Makes the engine tree that is compiled: overlay.py <output folder>

s25client/ is the unchanged upstream (a git submodule). This script copies the
parts that the build needs to the output folder, applies the edits of
patches/*.py and lays the files of port/overlay/ over the copy. Headers can be
replaced this way too: an include path in front cannot do that, because a
quoted include looks in the folder of the including file first.

An edit is (file, old text, new text) or (file, old text, new text, count).
The old text must be there exactly that many times (1 without a count): after
a submodule update that moves the text, the build stops here.

It writes only files whose content changed, so that a second run compiles
nothing again. The list of sources goes to <output folder>/sources.txt.
"""
import os
import re
import runpy
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ENGINE = os.path.join(HERE, "s25client")
OVERLAY = os.path.join(HERE, "port", "overlay")
if len(sys.argv) != 2 or sys.argv[1].startswith("-"):
    sys.exit("usage: overlay.py <output folder>")
OUT = os.path.abspath(sys.argv[1])

TREES = """libs/common libs/driver libs/libGamedata libs/rttrConfig libs/s25main
external/libendian external/liblobby external/libsiedler2 external/libutil
external/mygettext external/kaguya/include""".split()

# Not compiled. The reason is in NOTES.md, "Decisions after the scouts".
LEAVE_OUT = [
    r"(^|/)(tests?|examples?|win32)/",
    r"libutil/libs/network/src/(Socket|SocketSet|UPnP\w*|LANDiscovery\w*)\.cpp$",
    r"libutil/.*/(getExecutablePath|System_W\w*)\.cpp$",
    r"libs/rttrConfig/src/RttrConfig\.cpp$",
    r"libs/driver/src/DriverInterface\.cpp$",
    r"libs/s25main/drivers/DriverWrapper\.cpp$",
    r"libs/s25main/Debug\.cpp$",
    r"liblobby/src/Lobby(Client|Message)\.cpp$",
    r"desktops/dsk(Lobby|LAN|DirectIP|MultiPlayer|Test|Benchmark|TextureTest)\.cpp$",
    r"ingameWindows/iw(LobbyConnect|LobbyServerInfo|DirectIPConnect|DirectIPCreate|AIDebug|MapDebug|PlayReplay|MapGenerator)\.cpp$",
    r"libs/s25main/mapGenerator/(?!MapSettings)\w+\.cpp$",
    r"ogl/(DummyRenderer|glTexturePackerNode)\.cpp$",
]


def read(path):
    with open(path, "rb") as f:
        return f.read()


def main():
    files = {}
    for tree in TREES:
        top = os.path.join(ENGINE, tree)
        if not os.listdir(top) if os.path.isdir(top) else True:
            sys.exit(f"{top} is missing. Run: git submodule update --init (see the README)")
        for folder, _, names in os.walk(top):
            for name in names:
                if re.search(r"\.(c|cpp|h|hpp|inl|tpp)$", name):
                    path = os.path.join(folder, name)
                    files[os.path.relpath(path, ENGINE)] = read(path)

    laid = set()
    for folder, _, names in os.walk(OVERLAY):
        for name in names:
            path = os.path.join(folder, name)
            rel = os.path.relpath(path, OVERLAY)
            files[rel] = read(path)
            laid.add(rel)

    wrong = 0
    for name in sorted(os.listdir(os.path.join(HERE, "patches"))):
        if not name.endswith(".py"):
            continue
        for edit in runpy.run_path(os.path.join(HERE, "patches", name))["EDITS"]:
            rel, old, new = edit[:3]
            count = edit[3] if len(edit) > 3 else 1
            if rel in laid:
                print(f"patches/{name}: {rel} is replaced by port/overlay, an edit makes no sense")
                wrong += 1
                continue
            text = files[rel].decode("utf-8")
            found = text.count(old)
            if found != count:
                print(f"patches/{name}: {rel}: {found} times, not {count}: {old!r}")
                wrong += 1
                continue
            files[rel] = text.replace(old, new).encode("utf-8")
    if wrong:
        sys.exit(f"{wrong} edits do not fit")

    sources = sorted(r for r in files if r.endswith(".cpp") and not any(re.search(p, r) for p in LEAVE_OUT))
    files["sources.txt"] = ("\n".join(sources) + "\n").encode()

    written = 0
    for rel, data in files.items():
        path = os.path.join(OUT, rel)
        if os.path.isfile(path) and read(path) == data:
            continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
        written += 1
    # A file that is gone from the overlay or upstream must not stay behind.
    for folder, _, names in os.walk(OUT):
        for name in names:
            path = os.path.join(folder, name)
            if os.path.relpath(path, OUT) not in files:
                os.remove(path)
    print(f"overlay: {len(sources)} sources, {written} files written")


main()
