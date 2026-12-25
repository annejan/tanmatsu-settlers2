# NOTES: The Settlers II (Return to the Roots) on the Tanmatsu

## The human's answers
- 2026-12-25: "the file is in the downloads . . /port-game I'd say":
  `~/Downloads/setup_the_settlers_2_gold_1.5.1_(30319).exe` (GOG Gold 1.51). Nothing else said yet.

- 2026-12-25: "not near computer use other means to copy", "know I can't press any buttons": copy over
  badgelink; until the human is back every badge step must work with no key press and must leave the badge
  in badgelink mode. No start of an untested build that could loop or hang without a way back over USB.

- 2026-12-25: "yes you may continue plz", to: remove Kingdoms, Dark Forces and Prince of Persia from AppFS (their
  copies in /sd/apps stay), install the debug build and run the silent test. Done.

## Defaults told to the human (no objection seen yet)
- Engine RttR, 800x480, USB mouse plus keys, GPL-2.0-or-later with REUSE, no push before the human says so.

## Decisions
- Engine: Return-To-The-Roots/s25client ae98f3f (2026-11-30), an unchanged submodule at
  `components/s25rttr/s25client`. The only complete engine for this game. OpenGL is its only renderer.
  Nested submodules in use: libendian, liblobby, libsiedler2, libutil, mygettext, kaguya.
- Scaffold: tanmatsu-homm2 f7dba7e (committed state). Kit: tanmatsu-port-kit 8a93df8.
- Slug `com.annejan.settlers2`, release macro `S2_RELEASE`, port file prefix `s2_`, component `s25rttr`.
- Data on the card: `/sd/settlers2/S2/{DATA,GFX}` (the game) and `/sd/settlers2/RTTR` (the engine's files).

- Copy to the card as archives, one `fs_upload` each (the tool takes one file a call, the game has 291):
  `/sd/settlers2/s2data.tgz`, 12,183,001 bytes, sha256 d8e2aaae...e137d0, holds `S2/DATA` and `S2/GFX` (37 MB
  unpacked, checked identical on the PC). The app must unpack `*.tgz` in its folder at the start, before the
  "game data not found" check: ustar, gzip (port/platform/unpack.c).
- Also on the card since 2026-12-25: `rttr.tgz` 1,949,549 bytes (sha256 024dd056...) and `music.tgz` 14,289,711 bytes
  (sha256 c1ad547f...). Sizes checked on the card; the unpacker checks the CRC. Made with
  `tools/make-data.py -o <folder> ~/Projects/ref-settlers2/host/share/s25rttr/RTTR` (that folder has the languages, the
  submodule has not). Copies of all three: `~/Projects/ref-settlers2/card`.

## Fit check (PC, 2026-12-25)
- Code: all engine files with the badge compiler at -Os, trial link with --gc-sections: text, rodata and unwind
  tables 2,722,298 bytes without ESP-IDF; .eh_frame 465 KB and .gcc_except_table 125 KB of it. Limit 3,276,800.
- .bss 1.79 MB (to PSRAM).
- `uint32_t` is `unsigned long` on this target: GamePlayer.cpp, iwStatistics.cpp, noMovable.cpp and libsiedler2's
  ArchivItem_Map.cpp do not compile unchanged; also getExecutablePath.cpp (unknown platform) and Socket.cpp.
- Lua 5.3 needs `-DLUA_32BITS`.
- World simulation only (`ai-battle`, 4 computer players, 60000 game frames = 50 min of play, 64-bit heap peak):
  MAPS4/MAP01 9.9 MB, MAPS3/OMAP14 26.7 MB. 8000 to 9000 game frames a second on the PC; the game needs 20.

## Badge protocol
- `badge_claim` with `sd_folders: ["/sd/settlers2"]`, `appfs_install`, `badge_release`.
- AppFS on 2026-12-25, after the install: settlers2 47 pages (debug), Jedi Knight, Syndicate, Graceloader, 13 pages free.
  Kingdoms, Dark Forces and Prince of Persia went with the human's word; they still start from /sd/apps when there is
  room. Only the human says which app goes.
- Other sessions share AppFS: the debug build must stay at 47 pages (3,080,192 bytes). Check before every install.
- 2026-12-25, about 09:15: the owner said to the scrollkeeper session (as that session passed it on) that sound tests
  on the badge are fine by day.
- Test without a person: upload `tools/badge-tests/first.txt` as `/sd/settlers2/autotest.txt` before every start. The
  test is silent unless its second line is `sound`. Without the file a debug build leaves after 300 s with no key press.
- PC tests: `components/s25rttr/port/badge/test/run.sh OUTPUT [MUSIC.ogg]`; scripts of the integrator and the reviewers in
  `~/Projects/ref-settlers2/scout-work/pc-tests`.

## Builds
| # | Commit | What changed | Result |
|---|---|---|---|
| 1 | a51b036 | first build on the badge | unpacks 3 archives in 53 s, starts, display works; stops with "Path .../LSTS already added" (FAT has no inode numbers); back in the launcher by itself |
| 2 | port/shim/fat_identity.h | a number per path for Boost | `first.txt` to its end: 193 s, exit 0, 12 pictures, all looked right. Start to menu 6 s, map 64x64 loads in 5 s |

Build 2, measured on the badge, Thor's Island 64x64 with one easy computer player, volume 0:

| | Menu | Game, first minute | Game, building help on |
|---|---|---|---|
| pictures a second | 14 to 16 | 30 (the limiter) | 27 |
| draw, ms a picture | 49 to 56 | 28 | 35 |

The game step takes 1.1 to 1.6 ms a picture. Music takes 250 to 300 ms a second of the other core. In the game 281 KB of internal RAM
and 20.8 MB of PSRAM are free. Profile of the last minute: 34 % copies the cached terrain picture
(`TileCache::copy`, memcpy from PSRAM to PSRAM), about 25 % draws sprites. Nobody has heard the sound yet, or used
the keyboard or a mouse.

More runs with build 2 (`tools/badge-tests`):
- `save.txt`, `load.txt`: a game on Thor's Island saves (12 KB) and loads again after a new start.
- `big.txt`: Through the Desert, 240x192, six easy computer players. 27 pictures a second at first, 25 later at 2.5 times
  the speed. The game step takes 2.6 to 7 ms a picture, 59 ms at the longest. The map loads in 11 s. 6.8 MB of PSRAM are free at the start, 6.2 MB after
  about 11 minutes of game time. A save took about 12 s from the click, in which the game stood still, and free PSRAM went down to 2.2 MB.

Build 3 (8983868), `compare.txt`, the same map, measured on the badge:

| Terrain copy | draw, ms a picture | the copy itself, ms | pictures a second |
|---|---|---|---|
| CPU | 34 | 12.6 | 27 |
| DMA, the drawing waits | 29 | 6.7 | 30 (the limit) |
| DMA, only the needed lines wait | 24 | 8.4, of it 0.2 waited | 30 (the limit) |

- The first two copies were compared with the source: 0 of 384000 pixels differ. No blink was looked for: nobody was
  at the badge.
- Main menu: 24 pictures a second in place of 15. In-game windows as large as the save window: 17 pictures a second.
- A save without bzip2: 0.6 s to collect 2.6 MB, 8.2 s to write it. Free PSRAM goes down to 3.4 MB. The writing went
  through stdio at 0.3 MB a second. Build 4 (eeb150f) writes and reads through an aligned buffer.

Build 4 (eeb150f): the same save takes 0.6 s to collect and 0.9 s to write 2.6 MB. Loading it took about 28 s from the
click to the lobby: the engine copied the file and packed it with bzip2 in the server and in the client.
Build 5 (eea8329): the lobby comes at once (longest stop 0.4 s), then 12 s until the game runs. The first Roman
mission starts with `campaign.txt`: the diary, then the map, 30 pictures a second, 20.7 MB of PSRAM free.
The runs left things on the card: savegames a1, big1, big2 and test1, and the building help is switched on.
First playtest by the human (2026-12-25, build 5, crc32 0xc489c4f6): "Music, sound, USB mouse, badge keyboard all work
fine .. no flashes", then "awesome . . all works". The human asked how to get to the menu: M, F5 and Alt + Q are not
obvious. The app package is now on the card too, in /sd/apps/com.annejan.settlers2 (the debug build).
Release build of 7693bea (2,882,816 bytes, 44 pages): installed in AppFS and /sd/apps, starts and reaches the menu. The
human: "perfect", then "tiem for release".

Release 0.1.0 (2026-12-25): tag v0.1.0 = 90df3e3. The CI binary (2,882,816 bytes, crc32 0xd60ad01c) is installed in AppFS and
was started: main menu, 35 s, back with `badge_recover`. App store: Nicolai-Electronics/app-repository#364. CI takes 13.5
minutes a run. The copy in /sd/apps/com.annejan.settlers2 was gone at that install: the human had cleaned up.
Merged at 12:23 UTC (6bce392). The store serves all 6 files, the same as the release. Not tested: the install in the launcher.

On 2026-12-25 the history was rewritten once, before any push, to take folder paths of the PC out of old scout reports.
The commit ids in this file are the new ones.

## Lessons for the skill
- s25client gives every map and savegame from its own server to its own client: a copy to `MAPS`, bzip2 in both. On the
  badge that is worth a patch (`CompressedData.cpp`, `patches/memory.py`). In general: time each step of loading with a
  large file, not with a small one. Badge: yes. Belongs: storage-memory.md.
- A copy of a whole 800x480 picture from PSRAM to PSRAM: 12.6 ms with memcpy, 6.7 ms with the AXI GDMA (64-byte bursts,
  source at any even address), 8.4 ms while the CPU draws beside it. With a line fence (`rd_need()`, rd2d.h) the
  drawing takes 10 ms less a picture. Source: `port/terrain/badge/terr_dma.cpp`, build 3. Badge: yes. Belongs: display.md.
- `fwrite()` of large data is as slow as an unaligned `write()`: 0.3 MB/s. Source: build 3's save, 2.6 MB in 8.2 s.
  Badge: yes. Belongs: storage-memory.md, "Read speed" (it names reading only).
- ESP-IDF's FAT driver leaves `st_ino` and `st_dev` at 0. Boost's `equivalent()` is then always true and `copy_file()`
  always fails with EEXIST. Fix: `port/shim/fat_identity.h`. `host/test/fat_fs.c` is an LD_PRELOAD that makes the PC
  answer as FAT does (case, inode numbers, rename, refused names); it shows this failure without a badge. Run it
  before the first badge run. Source: badge build 1, `vfs_fat.c:712`. Badge: yes. Belongs: storage-memory.md,
  symptoms/2 (start-up).
- `git submodule add --reference` or a clone with alternates into a scratch folder breaks the port when the
  scratch folder is cleaned: tanmatsu-homm2's fheroes2 submodule says "unable to normalize alternate object path".
  Source: seen in that checkout, 2026-12-25. Badge: no. Belongs: scaffold.md, "First build, in order", step 3.

## Decisions after the scouts (2026-12-25)

Reports: `docs/scout/*.md`; `check.md` corrects the others and wins where they differ. Their sources and logs:
`~/Projects/ref-settlers2/scout-work`. None of it ran on the badge: every badge time in there is a model.

- **Changing upstream:** the submodule stays unmodified. At configure time `libs/s25main` and `external/libsiedler2` are
  copied to the build folder, our files are laid over the copy, and find-and-replace edits must match exactly once.
  An include path in front does not work for `ogl/glSmartBitmap.h` and `ArchivItem_BitmapBase.h`: two class layouts
  in one program, with no error (check.md 2.1).
- **Drawing:** no OpenGL. Run-length 8-bit sprites (typed runs: colour, player shade, shadow; shadows first) into one
  800x480 RGB565 picture, all through one `rd_target`. Own small `glad/glad.h` for GameWorldView.cpp only.
- **Terrain:** own TerrainRenderer with a cached 1024x512 picture. It reads clip, origin and target from `rd_target`.
- **Zoom:** 1 only. The zoom keys and the wheel zoom go.
- **Screen:** 800x480, one edit of MinWindowSize; window fixes from `docs/scout/ui-fixes.py`.
- **Client and server:** in-process pipe (`pipe_socket.cpp`), no lwIP, no LAN. Both turn up to 6 times a picture with a time
  limit, or the game slows down with the frame rate.
- **Left out:** lobby, LAN, direct IP, map generator, replays, debug windows, test desktops, crash upload, updater.
- **C++:** exceptions and RTTI on, `-Os -msave-restore`, -O2 for hot files, uint32_t as `unsigned int` in every C++ file
  that shares functions with the engine. No throw in a frame: one throw may cost tens of ms.
- **Libraries:** Boost 1.86.0 as a vendored subset, Lua 5.3.6 (LUA_32BITS) and bzip2 as submodules.
- **Memory:** Latin fonts.lst made on the PC, shared palettes, no load screens at start, music by path, sounds at 11 kHz, fog
  only for real players, own CompressedData and Savegame. Saving does not fit without the last two.
- **Sound:** stb_vorbis from the card on core 1, attached with --wrap; RttR's 14 OGG files.
- **Order:** host build and badge link of one and the same set first; the replacements were never linked together.

Open, to measure on the badge first: a whole frame, free internal RAM, load time from the card, longest AI step (model: 0.2 to
1.2 s on large maps), start of a game with AIs (model: 1 s on 64x64, 22 s on OMAP14 with 4 AIs).

## Scratch space

/tmp is a 30 GB tmpfs that all sessions share; writes failed at about 80 % on 2026-12-23. Delete build trees there as soon as an
agent is done, and give the next agents one build tree each. The scouts' reports name paths in /tmp that are gone: the
sources are in `~/Projects/ref-settlers2/scout-work`, the unpacked game in `~/Projects/ref-settlers2/host/share/s25rttr/S2`.

## Limits known before the first badge run

- Largest map: it fits. The badge has 6.2 MB free on 240x192 with six computer players. On the PC (64-bit) the
  heap of that game grows from 33.3 to 35.6 MB in 90 minutes of game time, and slower towards the end. A save needs
  about 3 MB for a moment. Longer games and harder computer players are not measured. No limit is set.
- `patches/options.py` hides the options that do nothing here. The map tabs RTTR, Other and Sea are empty.
