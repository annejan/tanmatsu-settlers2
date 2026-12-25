# Memory in play (key: memory)

Marks: [M] measured, [R] read in the source, [G] guessed or modelled from the measured parts. KB = 1024 bytes, MiB = 1048576 bytes.
`$W` = <scratch>/work/memory, `$E` = ~/Projects/ref-settlers2/s25client.

## 1. Method

- `$W/b32/probe` is the complete upstream client (all of libs/s25main, libsiedler2, lua, boost) built with `g++ -m32`, with upstream's own
  `tests/mockupDrivers/MockupVideoDriver` and `DummyRenderer` (no OpenGL memory), 800x480. Every malloc/new is counted at the size a TLSF heap
  would use (round up to 4, at least 12, plus 4) and is stored with its call stack. Build: `$W/gen.py`, `$W/link.sh`. Source: `$W/probe.cpp`.
- A 32-bit x86 build is a valid stand-in for the badge: 57 engine types have the same sizeof on i386 and rv32imafc [M] (`$W/sz.cpp`, `sz32.txt`, `szi386.txt`).
- Run: `$W/go.sh <tag> <port> <map> <gf,gf,..> aijh aijh`. Logs: `$W/out/*.log`. Categories: `$W/sym.py` with `$W/rules.txt`.
- The normal 64-bit client under Xvfb was also started and played (Mesa, EGL). Its heap is useless: 447 MB in the lobby and 520 MB in the game [M],
  because Mesa and SDL are inside the count. The numbers below come from the 32-bit build only.
- Two AI players (Romans) play each other. One of them stands for the human, so a real 1v1 has one AI's maps less.
- 1 GF = 50 ms at Normal speed (GameConsts.h:15), so 48000 GF = 40 minutes of play.

## 2. Live heap of the UNMODIFIED engine, 32-bit [M]

| Point | live KB | highest since the point before | blocks |
|---|---|---|---|
| before loading | 154 | 228 | 1,979 |
| main menu | 245,858 | 311,391 | 366,631 |
| game lobby (64x64) | 246,053 | 311,404 | 367,003 |
| 64x64 loaded (MAP02.WLD) | 273,311 | 304,515 | 404,914 |
| 64x64, 48000 GF | 273,714 | 274,738 | 410,057 |
| 128x128 loaded (Insel3.swd) | 283,251 | 308,145 | 406,706 |
| 128x128, 48000 GF | 283,678 | 283,708 | 414,649 |
| 256x256 loaded (TAL018.SWD) | 322,844 | 323,868 | 410,882 |
| 256x256, 48000 GF | 323,108 | 323,164 | 416,141 |
| 240x192, 4 AIs, loaded (OMAP14.WLD) | 312,118 | 317,054 | 414,131 |
| 240x192, 4 AIs, 60000 GF | 313,055 | 313,094 | 433,756 |

Conclusions:
- The menu alone needs 9 times the badge's memory. The cause is resources, not the simulation.
- The simulation hardly grows: 0.3 to 0.9 MiB in 40 to 50 minutes. There is no leak to fear in play.
- The map costs 825 bytes a node now: (322,844 - 273,311) KB / 61,440 nodes, with 2 AIs.

### Split (KB) [M]

| Category | menu | 64x64, 48000 GF | 128x128, 48000 GF | 256x256, 48000 GF | 240x192, 4 AIs |
|---|---|---|---|---|---|
| fonts: 6 BGRA sheets + glyph map | 121,746 | same | same | same | same |
| fonts: 72,234 glyph items of fonts.lst | 86,081 | same | same | same | same |
| music: 14 whole .ogg files | 14,280 | same | same | same | same |
| menu.bmp (1920x1080 BGRA), logo.bmp | 8,249 | same | same | same | same |
| UI: RESOURCE.DAT, IO.DAT, io_new | 6,997 | same | same | same | same |
| 21 load screens + 2 set-up pictures | 6,936 | same | same | same | same |
| sound effects | 1,365 | same | same | same | same |
| translations | 91 | same | same | same | same |
| sprites: LST files (1 nation) | - | 16,872 | 16,862 | 16,862 | 16,862 |
| sprites: JOBS.BOB, CARRIER.BOB | - | 5,942 | 5,942 | 5,942 | 5,942 |
| glSmartBitmap item vectors (heap part) | - | 919 | 919 | 919 | 919 |
| terrain textures (LBM) | - | 66 | 66 | 66 | 66 |
| terrain renderer | - | 1,698 | 6,584 | 26,052 | 18,372 |
| world nodes (MapNode) | - | 800 | 3,201 | 12,802 | 9,001 |
| AI node and resource maps | - | 416 | 1,664 | 6,656 | 9,360 |
| pathfinding nodes | - | 272 | 1,088 | 4,352 | 3,060 |
| network copies of the map file | 0 | 120 | 460 | 1,821 | 1,279 |
| minimap | - | 65 | 226 | 792 | 610 |
| viewer visual nodes | - | 17 | 65 | 257 | 181 |
| simulation, events, figures, map objects, AI lists | - | 585 | 659 | 649 | 1,460 |
| in-game UI windows and border | - | 111 | 111 | 111 | 112 |

- The highest point while loading (311 MB) is `glFont::glFont` (ogl/glFont.cpp): 32-bit sheets for 24,078 glyphs per font.
- `libsiedler2::ArchivItem_BitmapBase` holds its OWN copy of the 256-colour palette (`palette_`, set by `setPaletteCopy`): 804 bytes for each
  picture. In the menu 72,941 copies = 57.6 MB, in a game 80,714 copies = 63.7 MB [M].
- `ArchivItem_Bitmap_Player` keeps two full buffers (colours and `tex_pdata`), neither cropped.

## 3. .bss, 1,789,752 bytes (nm -S of trial.elf) [M]

| Bytes | What |
|---|---|
| 1,756,520 | `getGlobalLoader()::loader`, the `Loader` object: about 16,200 `glSmartBitmap` of 108 bytes in fixed arrays |
| 13,608 | `LOAD_SCREENS`: 27 copies, one for each source file that includes rttrConfig `files.h` (const std::string array in a header) |
| 3,200 | `FIGHT_ANIMATIONS` |
| 5,000 | two Mersenne Twister states (`getSoundRng`, `getAnimalRng`) |
| 1,872 | `WARE_NAMES`, `JOB_NAMES` |
| about 9,500 | libstdc++ locale, newlib, small items |

Arrays inside `Loader` (sizeof on rv32 [M]): bob_jobs_cache 984,960 (5 nations), carrier_cache 414,720, fight_cache 178,200, building_cache 64,800,
animal_cache 46,656, fat_carrier_cache 25,920, tree_cache 14,580, flag_cache 12,960, donkey and boat 5,184 each, granite 1,296.
- 64 of the 108 bytes are `texCoords` (ogl/glSmartBitmap.h), useless without OpenGL. Without them: 44 bytes each, 0.72 MB in all.
- 5 nations are reserved; a 1v1 uses at most 2. `new Loader` in PSRAM or a PSRAM .bss fragment is mandatory: internal RAM is 300 KB.

## 4. Size of a node on the badge [M]

| Type | bytes | Note |
|---|---|---|
| MapNode | 200 | 160 of them are `std::array<FoWNode, MAX_PLAYERS=8>` (gameTypes/MapNode.h) |
| FoWNode | 20 | per player and node, always for 8 players |
| NewNode / FreePathNode | 36 / 32 | pathfinding/NewNode.h, two map-sized arrays |
| AIJH::Node | 16 | per AI; plus 9 `NodeMapBase<int>` in AIResourceMap = 36, so 52 bytes per AI and node |
| TerrainRenderer | 238 + 84 per border triangle | Vertex 36, Borders 32, terrain 2, two triangles of 84 each; measured 407 to 415 in all |
| VisualMapNode / minimap | 4 / 12 | minimap: enum as int 4, BGRA texture 8 |
| map file copies | 28 | GameServer and GameClient each keep a vector whose capacity is the uncompressed size (CompressedData.cpp) |

Other sizes: Loader 1,756,520; GamePlayer 11,868; noFlag 136; nofCarrier 116; nobMilitary 244; nobHQ 1,120; noTree 32; GameEvent 20; fowTree 8.
FoW objects are small: 5 KB at most in the runs.

## 5. Sprite archives [M]

`probe x walk` loads every nation, both seasons and all three landscapes. "heap now" = as upstream keeps it. "crop8" = 8 bits a pixel, cropped to the
visible area, player colours merged. "runs" = crop8 with transparent runs removed (1 byte a run). Table script: `$W/est.py`.

| Archive | pictures | heap now KB | crop8 KB | runs KB |
|---|---|---|---|---|
| MAP_0_Z / MAP_1_Z / MAP_2_Z | 1125 | 5,968 / 5,903 / 5,976 | 789 / 724 / 797 | 451 / 419 / 450 |
| ROM_BOBS (always loaded, all nations' fights) | 1803 | 2,857 | 615 | 449 |
| JOBS.BOB / CARRIER.BOB | 2365 / 698 | 4,699 / 1,194 | 474 / 109 | 407 / 93 |
| BOOT_Z / BOAT | 42 / 48 | 902 / 103 | 114 / 30 | 54 / 20 |
| one nation: x_Z + icons | 262 to 276 | 1,690 to 1,840 | 439 to 510 | 236 to 271 |
| map_new (military flag, one sign) | 5 | 1,193 | 1 | 0.9 |
| charburner + charburner_bobs | 280 | 977 | 261 | 165 |
| leather_bobs | 580 | 1,575 | 170 | 144 |
| wine_bobs | 512 | 1,376 | 174 | 133 |
| MIS0..5BOBS | 46 | 117 | 78 | 38 |
| RESOURCE.DAT | 398 | 6,181 | 5,770 | 482 |
| IO.DAT | 264 | 714 | 476 | 393 |
| fonts.lst, all | 72,234 | 85,454 | 8,540 | - |
| fonts below U+0180 (Latin) | 519 | - | 107 as one sheet, 214 with the outline sheet | - |

- One 1v1 with 2 different nations: common 2,819 + nations about 950 = 3.7 MB crop8, or 2.4 MB as runs. As upstream keeps it: 24 MB.
- RESOURCE.DAT must be stored as runs: cropping does not help (screen borders are frames around a transparent middle).
- Glyphs below U+0530 (adds Greek and Cyrillic): 717, one sheet 147 KB.

## 6. Map sizes [M] (`$W/maps.py`, full list `$W/maps.txt`)

Read from the second header (width and height after the 0x2711 mark), 228 maps, no bad file.

| Folder | <=64² | <=96² | <=128² | <=160² | <=192² | <=224² | <=256² | more |
|---|---|---|---|---|---|---|---|---|
| S2 MAPS (Roman campaign) | 1 | 1 | 4 | 4 | | | | |
| S2 MAPS2 (world campaign) | | 2 | 2 | | 1 | 4 | | |
| S2 MAPS3 (free play) | | 6 | 2 | 6 | 2 | 2 | | |
| S2 MAPS4 (free play) | 2 | 2 | 5 | 3 | | | | |
| RTTR NEW | 1 | 8 | 9 | 1 | 4 | 3 | 2 | |
| RTTR OTHER | 6 | 27 | 34 | 25 | 18 | 6 | 13 | |
| RTTR SEA | 1 | | 3 | 7 | 4 | 1 | 5 | 1 |

(Classes are by number of nodes: 224x176 counts as <=208².) 116 of 228 maps have 128x128 nodes or fewer. The largest is 260x260.
Largest S2 maps: EUROPE 224x224 (6 players), NAMERICA 208x240 (3), OMAP14 240x192 (7), AFRICA 208x208 (4), OMAP04 224x192 (4).
Campaign: MISS200 64x64 with 7 player slots, the largest is MISS205 192x128 (24,576 nodes, 3 players).

## 7. Estimate for the badge [G, built from the measured parts] (`$W/fit.py`)

Fixed part in MiB:

| Part | "stock types" | "lean types" |
|---|---|---|
| Loader caches: .bss + item vectors | 1.7 + 0.9 | 0.7 + 0.4 (glSmartBitmap without texCoords, pooled items) |
| sprites, 2 nations | 3.7 (crop8) | 2.4 (runs) |
| bitmap objects, 8,000 at about 116 bytes | 0.9 | 0.9 |
| UI pictures as runs, Latin fonts, terrain textures | 1.3 | 1.3 |
| one background, translations, windows | 0.6 | 0.6 |
| effects at 11 kHz, driver copies, music ring and decoder (audio.md) | 1.2 | 1.2 |
| 2 screen pictures RGB565, task stacks | 1.7 | 1.7 |
| Sum | about 11.8 | about 9.2 |

Per node, 1 human + 1 AI: stock 373 bytes (MapNode 200, path 68, AI 52, map copies 28, minimap 12, viewer 4, software terrain cache 8 [G]).
Lean 221 bytes: FoW only for real players (44 + 20 x players), minimap in RGB565, no map copies.

| 1v1 | stock types | lean types | 28,443,112 B free less 4 MiB = 23.1 MiB |
|---|---|---|---|
| 64x64 | 13.7 MiB | 10.5 MiB | both fit |
| 128x128 | 18.5 MiB | 13.6 MiB | both fit |
| 256x256 | 36.3 MiB | 24.2 MiB | neither fits; lean leaves only about 2.9 MiB |

Largest map with 4 MiB to spare:

| Players (1 human, others AI) | stock types | lean types |
|---|---|---|
| 2 | 170x170 | 246x246 |
| 4 | 147x147 | 188x188 |
| 7 | 123x123 | 145x145 |

With every seat filled, stock types run 37 of the 49 S2 maps and 142 of all 228; lean types 41 of 49 and 168 of 228. As 1v1 (other seats closed), lean runs all 49 S2 maps.
Not with all seats, lean: MAP07, OMAP10, OMAP11, OMAP14, OMAP04, AFRICA, NAMERICA, EUROPE.
Error of the model: about 2 MiB (the fixed part of drivers and stacks, and 8 bytes a node for the terrain, are guesses).

## 8. Saving a game needs a second budget [M]

| Map | extra heap during `GameClient::saveToFile` |
|---|---|
| 64x64 | 8.1 to 8.5 MB |
| 128x128 | 10.0 to 10.3 MB; 3.8 MB with bzip2 level 1 |
| 256x256 | 18.1 to 18.2 MB |
| 240x192, 4 AIs | 16.9 to 17.2 MB |

- bzip2 level 9 takes 7.4 MB for its tables (CompressedData.cpp `compress`, level 9). The same call runs at every game start, twice, for the map file.
- The rest is three buffers at the same time: `Serializer` (grows by doubling, so old + new together), a full copy in `Savegame::writeGameData`
  (Savegame.cpp:102), and an output buffer of 1.01 times the input. The data is 865,119 bytes at 128x128 (53 bytes a node), 2.9 MB at 240x192 with 4 AIs.
- So 4 MB to spare is NOT enough to save with upstream's code on any map size.

## 9. What to change, in order of gain

1. **fonts.lst** (208 MB): a host tool writes `fonts.lst` with the glyphs below U+0180 (or U+0530) for the card. Replace `ogl/glFont.cpp`: one 8-bit sheet, not
   two BGRA sheets, and release the glyph archive after `Loader::loadFonts`. Never let upstream's file reach the badge: if the card has it, cap the glyph index.
2. **Palette copies** (6 to 58 MB): shim header `libsiedler2/ArchivItem_BitmapBase.h` plus own `ArchivItem_BitmapBase.cpp`: `palette_` becomes a pointer into a
   small table of shared palettes (`setPaletteCopy` and `setPalette` look up an equal one). About 10 different palettes exist.
3. **Sprite pixels** (game: 24 MB to 2.4-3.7 MB): in the same shim, store cropped 8-bit runs after load, player colours as indices 128 to 131 in the same byte.
   Pack in `ArchiveLoader::load` (resources/ArchiveLoader.cpp, find-and-replace copy or `--wrap`), archive by archive, so that the peak is one archive.
   Users that read pixels need an unpack path: customborderbuilder.cpp, Loader.cpp `extractTexture`/`extractAnimatedTexture`/gateway, controls/ctrlMapSelection.cpp.
4. **Music** (14.3 MB): `Loader::loadSounds` must keep only the path; stream from the card.
5. **Pictures** (15.2 MB): `Loader::loadFilesAtStart` must not load the 21 `LOAD_SCREENS`, setup013, setup015, menu.bmp and logo.bmp. Load on the first
   `getImageN` and keep one picture. Users: dskMenuBase, dskIntro, dskLobby, dskLAN, dskOptions, dskCredits, dskSelectMap, dskGameLobby,
   dskCampaignSelection, dskCampaignMissionSelection, dskGameLoader, dskTest. Ship menu.bmp as 800x480, 8 bits (375 KB, not 8.1 MB).
6. **Terrain renderer** (26 MB at 256x256): do not keep `gl_vertices`, `gl_texcoords`, `gl_colors`, `Borders`, `Vertex`. Own TerrainRenderer.cpp and .h that compute from
   MapNode (altitude, shadow, t1, t2) for the visible rows, at most 8 bytes a node.
7. **Sound effects** (1.35 MB to 0.35 MB): own convertSounds.cpp that keeps 11 kHz; the mixer resamples.
8. **Loader .bss** (1.76 MB): shim `ogl/glSmartBitmap.h` without `texCoords`; put the object in PSRAM; allocate the per-nation caches for used nations only.
   The numbers in render2d.md (16-byte object) go further.
9. **MapNode** (12.5 MB to 5.3 MB at 256x256 with 2 players): shim `gameTypes/MapNode.h` where `fow` is a small class with `operator[]`, `size`, `begin`, `end` over a pool of
   nodes x real players. Users [R]: World.cpp:174, 313, 386, 504; GameWorldBase.cpp:317-332; GameWorldViewer.cpp:321, 334; GameWorld.cpp:1144, 1218, 1242; MapLoader.cpp:221-224, 295;
   nofCatapultMan.cpp:117; MapNode.cpp:33, 72. MapLoader.cpp:221 loops to MAX_PLAYERS: give indices past the real count one shared dummy node.
   `MapNode::serialize` writes only numPlayers entries, so the savegame format does not change. Do not lower MAX_PLAYERS: 7-player maps would be refused.
10. **Savegame**: own CompressedData.cpp with bzip2 level 1 (1.2 MB, file 57 KB in place of 50 KB at 128x128) and `shrink_to_fit`; own `Savegame::writeGameData` that compresses
   from `sgd.getData()` straight to the file in pieces (format needs the compressed size first: seek back). Reserve the Serializer before `makeSnapshot`.
11. **AI maps** (52 bytes a node and AI): `NodeMapBase<int>` in AIResourceMap.h:49 to int16 saves 18 bytes a node and AI, if no value passes 32767 [not checked].
12. **Minimap**: 8-bit enum and RGB565 texture: 12 to 5 bytes a node.

Load lazily or drop:
- Nations: upstream already loads only the nations in the game (`GameLoader::initNations`). But `Loader::files_` never forgets: a second game with other nations or
  another landscape adds to the first (up to 1.8 MB a nation, 6 MB a landscape as upstream keeps them) [R]. Erase the old game's archives in `Loader::loadFilesAtGame`.
- Addons: `loadFilesAtGame` always loads charburner, charburner_bobs, wine_bobs, leather_bobs (3.9 MB now; 0.6 MB crop8), also when the addon is off (Loader.cpp:529-535).
  `fillCaches`, `getNationIcon`, `getWareTex`, `getJobTex` read them with no null check. Safe way: load an archive of the same size with one shared empty picture when the
  addon is off. After packing the gain is only 0.4 to 0.6 MB, so do it last.
- map_new: 1.2 MB now, 1 KB after cropping. Nothing else to do.
- MIS1..5BOBS: 67 KB cropped. Keep.
- ROM_BOBS: holds the fight pictures of all nations; about 0.45 MB as runs. Keep.

## 10. Not known

- Free PSRAM with this app's own drivers and stacks; 28,443,112 bytes is a Duke3D figure (choosing.md).
- Fragmentation: 400,000 blocks now, about 30,000 after items 1 and 2 [G].
- Lua campaign scripts were not run; the heap of the Lua state in a mission is not measured.
- Loading a savegame was not measured. bzip2 decompress needs 3.7 MB for files written at level 9 [G, from the bzip2 manual].
