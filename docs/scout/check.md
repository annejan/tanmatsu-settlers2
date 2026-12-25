# Check of the seven scout reports (key: check)

Marks: [M] measured here, [R] read here, [G] calculated from a model or guessed. Nothing ran on the badge.
`C` = <scratch>/work/check, `E` = ~/Projects/ref-settlers2/s25client, `S` = E/libs/s25main.

## 1. Verdict

No claim was found that stops the port. The plan holds after these corrections:

1. Two header shims of memory.md do not work through the include path. Lay a copy of `libs/s25main` AND of `external/libsiedler2` over in the build folder.
2. The memory model leaves out the fixed 1.5 MB of the terrain cache. The largest 1v1 map drops from about 246x246 to about 232x232.
3. Nobody measured the game step. Its average is cheap, but the AI has single steps of 100 to 200 M instructions: freezes of 0.2 to 1.2 s [G].
   Starting a large map with 4 AIs costs 4,000 M instructions: about 20 s [G].
4. Nobody added up a whole frame, the internal RAM, or the load time from the card.
5. Nobody has linked the replacements together. That is the first thing to do.

## 2. Contradictions between reports

| Subject | Reports | Decide |
|---|---|---|
| Header replacement | memory.md 9 (shims for `ogl/glSmartBitmap.h`, `libsiedler2/ArchivItem_BitmapBase.h`), terrain.md 7 (folder in front) against render2d.md 7 (overlay copy) | Overlay copy for all. See 2.1 |
| Socket | platform `port/pipe_socket.cpp` (played a battle, a campaign mission, save, resume) against size `cut/loop_socket.cpp` (never run) | pipe_socket.cpp, plus size's `lan_stub.cpp`. Drop loop_socket.cpp |
| GL shim | terrain.md 7 reads translation, scissor and target from "the GL shim"; render2d.md does not ship one | terrain `draw()` reads render2d's `rd_target` (ox, oy, clip, px, stride) |
| Fonts | memory: one 8-bit sheet; render2d: glyphs as run sprites, no sheet | run sprites (own glFont.cpp only once) |
| glSmartBitmap | memory: 44 bytes, saves 1.0 MB; render2d: 16 bytes, saves 1.5 MB | same saving, do not add. 16 bytes |
| Player pixels | memory: merge as indices 128 to 131 in the same byte; render2d: typed runs | typed runs. Merging is only safe if no normal pixel uses 128 to 131; nobody checked that |
| MinWindowSize | ui, terrain, render2d each patch it another way | one edit of `VideoDriverWrapper.h:116` in the overlay. WindowManager.cpp:416 and Settings.cpp then need no clamp patch, only a rebuild |
| VideoDriverWrapper.cpp | ui: patched copy; render2d: own file | own file; it must keep the ui behaviour (one mode, no resize) |
| OpenMemoryStream | platform: shim for `mapped_file_source`; size: own OpenMemoryStream.{h,cpp} | size's file (compiled, and Boost.Iostreams goes). Its `fread` into `new char[n+1]` is not aligned: see 4.3 |
| Paths | platform `rttr_config.cpp`; size `stub/plat.cpp` | rttr_config.cpp |
| Audio attachment | audio: `--wrap` of loadDriver; platform `driver_static.cpp` also maps CreateAudioInstance, but its `loadDriverList(Audio)` returns an empty list | the wrap; keep the empty list |
| Map generator, iwAIDebug, dskMultiPlayer, dskDirectIP | ui patches them; size leaves them out | leave out, and drop those ui patches |
| Replays | size removes only the replay window; platform turns recording off | both |
| Zoom | render2d: 0.5 and 2 later; ui maps z keys and wheel to zoom; terrain can only do 1 | zoom 1, and remove the z keys and the wheel zoom |
| Second step (bands in internal RAM) | render2d's saving (77 to 92 % of line fills are the picture) and terrain's "17 to 22 ms with bands" both remove the same misses. With terrain's PSRAM cache the band is filled from PSRAM again | do not add the two savings. First build: PSRAM picture plus terrain cache |
| L2 line | render2d and terrain model 64-byte lines; the sibling's sdkconfig uses 128 | use 128 (`CONFIG_CACHE_L2_CACHE_LINE_128B=y`); the ranking stays, the milliseconds move |

The two patch scripts on the same files (`ui-fixes.py`, then `menupatch.py`: dskMainMenu.cpp, dskSinglePlayer.cpp) apply on top of each other with
all counts right [M: C/patch].

### 2.1 The include test [M]
`g++ -M` with the shim folder first on the include path (C/shimtest):
- `Loader.cpp`, `buildings/noBuilding.cpp`: `"ogl/glSmartBitmap.h"` gives **upstream's** file, because quotes search the folder of the includer first.
  `ogl/glTexturePacker.cpp` gets **the shim**. So one program would have two layouts of the same class, with no error message.
- `libsiedler2/ArchivItem_BitmapBase.h`: **both** files are included, because `ArchivItem_Bitmap.h` and four other headers name it in quotes from the same
  folder. The class is defined twice.
- These shims do work by include path: TerrainRenderer.h (only `world/GameWorldViewer.h:8`), `gameTypes/MapNode.h` (only `world/World.h:16`
  and MapNode.cpp), `boost/dll/shared_library.hpp`, `OpenMemoryStream.h` (only .cpp files in `src/`) [R].

## 3. Claims rechecked

| Claim | Result |
|---|---|
| bss: Loader 1,756,520 of 1,789,752 | holds, nm on trial.elf [M] |
| Layers one after another = composed picture | holds, log: 6,696 bitmaps, 18,226 layers, badpx=0. One nation and one landscape [R log] |
| World sprites median 189, max 630 quads; opaque 27,633 median, 213,534 max | holds, recomputed from tour.csv [M] |
| Type sizes equal on i386 and badge | holds, 57 types in both lists [R log] |
| Heap 246 MB menu, 273 to 323 MB game | holds, m256.log [R log] |
| Complete upstream image 3,523,024 bytes | the file has that size [M], but the link leaves out libsamplerate (undefined `src_*`), dlopen and GL [M: link/base/log]. With libsamplerate (1.47 MB) it would be about 5 MB. The conclusion (does not fit) is only stronger |
| Reduced images 3,059,008 / 2,935,376 / 2,885,520 | file sizes hold [M]. Undefined there: GL, `drivers::DriverWrapper`, nanosleep, fchmod, some pax functions [M] |
| Loop: slow pictures slow the game, 6 turns repair it | holds by reading: GameClient runs 1 step a call, and a missed network frame pauses the client by `rand()` up to 4 steps (GameClient.cpp:1327) [R] |
| Unmodified engine leaves 120 lines black; two windows trap the player | clamp read at VideoDriverWrapper.h:116, .cpp:482, WindowManager.cpp:416 [R]; windows not repeated |
| One palette and one landscape a map | holds, MapLoader.cpp getTerrainFromS2 [R] |
| Shim headers for glSmartBitmap and ArchivItem_BitmapBase | **refuted**, section 2.1 [M] |
| Largest maps 246, 188, 145 (lean, 2, 4, 7 players) | **refuted**, section 3.1 |

### 3.1 Memory model corrected [G, from their numbers]
fit.py has "software terrain cache 8 bytes a node" and no fixed part. terrain.md needs 5 bytes a node plus 1024 KB picture, 384 KB composites, about 160 KB
pictures and roads: 1.53 MB fixed. With that, 4 MiB to spare:

| Players | stock types | lean types |
|---|---|---|
| 2 | 158x158 (was 170) | 232x232 (was 246) |
| 4 | 136x136 (was 147) | 177x177 (was 188) |
| 7 | 113x113 (was 123) | 136x136 (was 145) |

The free PSRAM base is sound: homm2 logged 28.2 MB free at its first picture on the badge (its NOTES.md, build 5) [R].

## 4. What nobody looked at

### 4.1 The cost of a game step [M counts, G times]
Own driver over the 32-bit build (C/gfb.cpp, gfb3.cpp: the loop of ai-battle, commands fetched each step, `perf_event_open` user instructions).
36,000 steps = 30 minutes at normal speed. Times: instructions x 1.5 cycles + L2 misses x 230, 360 MHz.
Misses from callgrind with I1 32 KB, D1 64 KB, L2 256 KB 8-way 128-byte lines (64-bit build): 0.28 % of the instructions on OMAP14, 0.12 % on MAP02.

| Map, AI players | setup | mean step | 99 % | 99.9 % | largest | steps over 8.5 M (about 50 ms) |
|---|---|---|---|---|---|---|
| MAP02 64x64, 2 | 140 M | 0.19 M | 4.8 M | 14.7 M | 45.7 M | 70 |
| MISS205 192x128, 3 | 1,102 M | 0.36 M | 5.8 M | 21.6 M | 97.2 M | 186 |
| OMAP14 240x192, 2 | 2,108 M | 0.23 M | 4.9 M | 16.9 M | 44.9 M | 98 |
| OMAP14 240x192, 4 | 4,022 M | 0.37 M | 5.6 M | 28.6 M | 109.9 M | 212 |
| EUROPE 224x224, 6 | 4,465 M | 0.84 M | 10.4 M | 45.7 M | 204.4 M | 479 |

- Average: 0.7 to 1.3 ms of each 50 ms [G]. The simulation without AI is 0.01 to 0.13 M instructions. No problem.
- Freezes: 17 M is about 0.1 s, 40 M about 0.24 s, 110 M about 0.65 s, 204 M about 1.2 s [G]. On OMAP14 with 4 AIs: 81 steps over 17 M and 11 over 40 M in
  30 minutes. One step cannot be split, so platform.md's 40 ms limit does not help. The pointer stands still for that time.
- Cause [M, callgrind on OMAP14]: `BuildJob::executeJob` 64 % (road search `findPathAlternatingConditions` 30 %, position search 32 %, `AIResourceMap::updateAround` 26 %).
- Setup is 92 % `AIResourceMap::init` (S/ai/aijh/AIResourceMap.cpp:39): each point sums its whole radius again. About 1 s on 64x64, 6 s on MISS205, 22 s on
  OMAP14 with 4 AIs [G]. The six maps it fills (gold, iron, coal, granite, fish, stones) do not depend on the player [R: AIInterface.cpp getResourceRating], so
  compute them once and copy, or use the running sum that `calcResourceValue` already offers with a direction.
- Remedies, in order: move the pointer and its picture on core 1 so that a freeze is not visible there; cache `getMineResourceBehavior`; -O2 for ai/;
  default AI level Easy or Medium; draw a "loading" picture and feed the stall watchdog during setup.

### 4.2 A whole frame [G, from M and R parts]
| Part | ms | Source |
|---|---|---|
| The engine's own walk over the view, without pixels | 4.6, of it about 1.4 upstream terrain code that goes away | [M] 783,000 instructions and 2,120 misses a frame, C/drawp.cpp, 36 views on OMAP14 at step 6,000; not in any report |
| Terrain, cached: copy of 768 KB | 6 (DMA) to 10 (CPU) | terrain.md |
| Water redraw | up to 5, or 25 in one frame if not spread | terrain.md |
| World sprites | 2 median, 18 worst | render2d.md |
| Border and text; 3 to 4 windows open | 3; +17 | render2d.md |
| Game thread | about 15 to 25 normal, 40 to 60 with windows over a town | sum |
| Present: PPA rotation of 800x480 | about 20 on core 1 | port-game display.md:154, 328-331: 640x480 18.4 ms, 640x400 23 ms |

So 25 to 40 pictures a second in normal play, 15 to 25 with windows. Good enough for this game. Two pictures are needed, and the PPA, the terrain copy, the panel
scan-out and both cores share one PSRAM bus: measure this first on the badge. Leave out covered world sprites under windows.

### 4.3 Load time from the card [not measured by anyone]
- size's OpenMemoryStream reads a file with one `fread` into an unaligned block. Sibling numbers: stdio about 2.8 MB/s, aligned `read()` about 10 MB/s
  (port-game storage-memory.md:175-195) [R]. Use `read()` with the 128-byte rule. Sound conversion and font loading must be gone before the first start.
- Packing sprites to runs after each archive is new CPU work of unknown size. A packed cache file made on the PC, or written at the first start, is the way out.
- `CompressedData::compress` (bzip2 level 9, 7.4 MB of tables) runs twice at each game start. memory.md lists it only for saving in its decisions.

### 4.4 Internal RAM [nobody added it up]
homm2 had 36.7 KB of internal RAM free while running [R]. Asked for here: light table 34 KB, music and audio stacks 20 KB, later a 64 KB band, kernels in IRAM. That does not
fit beside homm2's settings. Main lever: `CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL=512` sends every small block inside first, and a game here has about 44,000 more
blocks than the menu [R: m256.log]. Set it to 64 or lower, leave the bands out, and print free internal RAM in the heartbeat.

### 4.5 Smaller gaps
- LUA_32BITS: memory's 32-bit build used it and loaded maps, but no mission script ran with it. platform's campaign test used 64-bit Lua numbers. Test one mission.
  Lua colours such as 0xFFc09c7c become negative 32-bit integers; kaguya casts them back through `lua_tointegerx` (type.hpp:478-500), so they stay right [R].
- Exceptions: size says tens of ms a throw [G]; platform counts none in normal play [M]. Consistent.
- Software doubles are used in the drawing path: `animation/*`, `CatapultStone.cpp`, `controls/ctrlMinimap.cpp`, `world/GameWorldView.cpp` [M: nm of the badge objects]. Few
  calls each; look only if a profile shows them.
- Saving: 8 to 18 MB extra heap with upstream code. This is a blocker for saving until CompressedData.cpp and Savegame.cpp are replaced. Put it before the first playtest.
- Nobody tested a second game after the first (`Loader::files_` keeps the old archives), nor a savegame load.
- Data: the user must own the game. RttR's data is GPL or CC0 by its own list, but the music is the original tunes: ship none of the original data in the app repository.
- The scouts' files are in a scratch folder on tmpfs. Copy them into the project now.

## 5. Order I would follow
1. Repository, overlay script (libs/s25main and libsiedler2 headers), size's flags, pipe_socket, driver_static, rttr_config, s2_main. Host build AND badge link of exactly this set.
2. Reduced fonts.lst, shared palettes, no load screens, music by path. Check menu heap on the host with memory's 32-bit probe: goal under 12 MB.
3. rd2d and terrain on one `rd_target`. Compare with the GL host build.
4. MapNode with fog only for real players, CompressedData and Savegame replacements.
5. First badge build: 64x64 map, 1 AI. Log frame parts, free PSRAM and internal RAM, longest game step, load time per archive.
6. AI setup and freeze work, then larger maps.

## 6. How to repeat
`C/gfb3 <map> <AIs> 100 36000`; `C/gfb64` under `valgrind --tool=callgrind --cache-sim=yes --I1=32768,4,64 --D1=65536,2,64 --LL=262144,8,128 --toggle-collect=MEASURE`;
`PORT=<free> C/drawp <map> 20000 x aijh aijh`. Set HOME to C/home, RTTR_PREFIX_DIR to the host folder and DEBUGINFOD_URLS to empty.
Limits: x86 instructions stand in for RISC-V ones; the 32-bit build is -O1, the 64-bit one -O3; two or more AIs play, no human; all players Roman.
