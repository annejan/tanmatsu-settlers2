# NOTES: The Settlers II (Return to the Roots) on the Tanmatsu

## The human's answers
- 2026-12-25: "the file is in the downloads . . /port-game I'd say":
  `~/Downloads/setup_the_settlers_2_gold_1.5.1_(30319).exe` (GOG Gold 1.51). Nothing else said yet.

- 2026-12-25: "not near computer use other means to copy", "know I can't press any buttons": copy over
  badgelink; until the human is back every badge step must work with no key press and must leave the badge
  in badgelink mode. No start of an untested build that could loop or hang without a way back over USB.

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
  "game data not found" check: ustar, gzip. NOT WRITTEN YET. RttR's own files go the same way later.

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

## Builds
| # | Commit | What changed | Result |
|---|---|---|---|

## Lessons for the skill
- `git submodule add --reference` or a clone with alternates into a scratch folder breaks the port when the
  scratch folder is cleaned: tanmatsu-homm2's fheroes2 submodule says "unable to normalize alternate object path".
  Source: seen in that checkout, 2026-12-25. Badge: no. Belongs: scaffold.md, "First build, in order", step 3.
