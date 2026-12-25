# Code size and toolchain (key: size)

Marks: [M] measured, [R] read, [G] guessed. Limit: 3,276,800 bytes (50 AppFS pages, tanmatsu-homm2 `partition_tables/16M.csv`).
Work folder `S=<scratch>/work/size` (scripts, patches, stubs, maps; a scratch folder, copy what you keep).

## 1. Result

It fits, with C++ exceptions and RTTI on, without an overlay and without a no-exceptions trick.

| Real ESP-IDF 6.0.2 image (`application.bin`, esptool elf2image) [M] | bytes | free |
|---|---:|---:|
| Everything upstream, -Os, IDF debug (`base`) | 3,523,024 | -246,224 |
| All cuts of section 3 (`full`) | 3,178,960 | 97,840 |
| + no demangler, no pax-gfx (`full-dem-nopax`) | 3,060,304 | 216,496 |
| Recommended engine flags, IDF -O2 with logs (`recmix-debug`) | 3,059,008 | 217,792 |
| same, IDF -Os with logs (`recmix-small`) | 3,006,848 | 269,952 |
| same, release (no log, no console), IDF -O2 (`recmix-release`) | 2,935,376 | 341,424 |
| same, release, IDF -Os, no error-name table (`recmix-relsmall`) | 2,885,520 | 391,280 |
| same as the line above, pax-gfx kept (`recmix-relsmall-pax`) | 2,928,544 | 348,256 |

"Recommended engine flags" (`recmix`) = -Os -msave-restore, 47 hot files at -O2, uint32_t as unsigned int (section 5).

What these images contain: the whole tanmatsu-homm2 platform (ESP-IDF, badge-bsp, port kit, USB HID, FATFS, its SDL2 shim,
stb_vorbis), the engine with its GL renderer code (ogl/, 45 KB), Lua, bzip2, Boost.Filesystem, the cut replacements.
Not in them: the software renderer, the sound mixer, the badge main and boot screen. Allow 60 to 100 KB for those [G].
So the expected first debug build is about 3.12 to 3.16 MB, and the release about 3.0 to 3.04 MB [G, from M].
The images are links only. They still have undefined symbols (section 3, end) and none was run.

Method: `S/app` is a copy of the tanmatsu-homm2 skeleton with a stub component `s25`, `CONFIG_COMPILER_CXX_EXCEPTIONS=y`,
.bss of `libs25.a` in PSRAM. `S/gen.py <variant> <flags>` writes a Ninja file with the real ESP-IDF C++ flags (picolibc specs,
xesploop, esp-base tune). `S/link.sh` puts the objects in `libs25.a`, repeats ESP-IDF's own link command and runs elf2image.
Check of the map reader: homm2's map sums to 2,784,835, its application.bin is 2,786,752 [M].

The older trial.elf (2,722,298) is not comparable: newlib and not picolibc, no ESP-IDF, and it had no GamePlayer, iwStatistics,
noMovable, ArchivItem_Map, Socket, Boost operations.cpp or bzip2 objects [M: they failed to compile in run4.txt / lib/*.err].

## 2. Where the bytes are

`mapsum.py link/base/app.map idf0`, everything in [M]:

| Group | image | text | rodata | eh_frame | except table |
|---|---:|---:|---:|---:|---:|
| ESP-IDF + kit + bsp (holds all merged strings, 100 KB of them are the engine's) | 729,574 | 520,756 | 192,118 | 10,752 | 122 |
| s25main, top folder | 350,065 | 244,604 | 14,194 | 73,056 | 17,906 |
| s25main/ingameWindows | 271,749 | 200,834 | 20,782 | 32,320 | 17,792 |
| libstdc++ | 269,565 | 180,942 | 21,106 | 59,076 | 8,276 |
| s25main/lua (kaguya bindings) | 222,309 | 142,682 | 24,909 | 34,804 | 19,914 |
| s25main/desktops | 194,035 | 141,608 | 9,170 | 28,412 | 14,840 |
| s25main/figures | 137,557 | 91,902 | 10,621 | 31,228 | 3,793 |
| libsiedler2 | 113,729 | 80,632 | 5,874 | 22,388 | 4,823 |
| s25main/world | 111,285 | 79,374 | 4,398 | 23,812 | 3,680 |
| Lua 5.3.6 | 103,961 | 99,082 | 1,807 | 0 | 0 |
| s25main/network | 103,330 | 68,984 | 5,627 | 23,752 | 4,955 |
| libGamedata (world data through Lua) | 92,862 | 65,670 | 4,293 | 15,508 | 7,379 |
| s25main/buildings | 89,560 | 61,040 | 7,511 | 18,016 | 2,990 |
| s25main/controls | 71,212 | 43,456 | 9,115 | 16,716 | 1,925 |
| s25main/ai | 66,284 | 47,348 | 3,638 | 13,780 | 1,518 |
| libc (picolibc) | 63,294 | | | | |
| s25main/mapGenerator | 58,272 | | | | |
| boost/program_options | 50,844 | | | | |
| libs/s25client (main) | 50,655 | | | | |
| libutil 41,749; nodeObjs 51,219; ogl 35,909; boost/filesystem 24,692; drivers 24,138; liblobby 23,703; glad 10,346 | | | | | |
| **Total** | **3,519,784** | 2,500,014 | 372,645 | 505,868 | 131,509 |

- Unwind data is 637 KB, 18 % of the image [M].
- By symbol, in the reduced image (`symsum.py`) [M]: kaguya 168 KB, iostream and locale 106 KB, vtables 52 KB, type names 34 KB,
  boost::format 32 KB, signals2 21 KB, boost::filesystem 18 KB.
- .bss: 1,819,606; 1,756,520 of it is one object, `getGlobalLoader()::loader` (Loader.cpp). It must go to PSRAM: use the
  linker fragment `S/app/components/s25/linker.lf` (same idea as homm2's) [M].
- Thread-local data is 60 bytes [M], so the homm2 boot crash (2,896 bytes) does not come back.

homm2 for comparison (its debug map) [M]: engine 1,707,510, merged strings 263,364, libstdc++ 177,549, pax-gfx 85,846, libc 58,710,
other platform about 490 KB. The same platform with a stub engine and exceptions on is 645,808 bytes (`link/platform`) [M].

## 3. What to leave out

Each line: the change when only that is cut from `base`, and the total when cut in this order [M: logs/single.txt, logs/cum.txt].
The desktops hold each other, so the single numbers do not add up.

| Cut | Files | alone | running total |
|---|---|---:|---:|
| Own main: no program_options, signals, migration, crash upload | libs/s25client/*, s25main/Debug.cpp, Boost.Program_options | 80,336 | 3,442,688 |
| Sockets, LAN discovery, UPnP (also drops lwip) | libutil/libs/network/src/{Socket,SocketSet,UPnP*,LANDiscovery*}.cpp | 82,656 | 3,359,440 |
| Online lobby | liblobby/src/Lobby{Client,Message}.cpp, dskLobby, iwLobbyConnect, iwLobbyServerInfo | 45,152 | 3,315,616 |
| LAN and direct IP screens | dskLAN, dskDirectIP, dskMultiPlayer, iwDirectIPConnect, iwDirectIPCreate | 33,680 | 3,294,896 |
| Map generator | mapGenerator/* but MapSettings.cpp, iwMapGenerator.cpp | 69,392 | 3,227,136 |
| Test, benchmark, texture test | dskTest, dskBenchmark, dskTextureTest | 26,560 | 3,201,744 |
| Debug windows | iwAIDebug, iwMapDebug | 12,976 | 3,189,088 |
| Replay window | iwPlayReplay.cpp | 8,910 | 3,177,168 |

With small replacements in place of the holes the total is 3,178,960 (`full`). Further, from `full` [M]:

| Option | saves | advice |
|---|---:|---|
| `--wrap=__cxa_demangle` (S/cut/demangle.cpp) | 23,728 | do it; kaguya only prints the name (kaguya/utility.hpp:248) |
| No pax-gfx | 94,928 (IDF -O2), 43,024 (IDF -Os) | do it; draw the boot text with a small font of your own |
| Own convertSounds.cpp (no libsamplerate, no 44.1 kHz copies) | 3,056, and the libsamplerate library itself is not needed | do it; see below |
| Credits, music player, addon windows together | 49,920 | keep them |
| AI (ai/, AIFactory) | 77,504 | keep: a single-player game needs it |
| Lua for running games (s25main/lua) | 324,768 | keep: campaigns and scripted maps |
| Replay.cpp (recording) | 4,112 | size is no reason; writing to SD may be |

- There is one real AI (AIPlayerJH) and DummyAI; there are no other variants to drop [R: factories/AIFactory.cpp:14-16].
- The updater (external/s25update) and editor (s25edit) are separate programs. They are not linked: 0 bytes [R].
- Addons are settings read by game logic everywhere; the code in addons/ is 2.4 KB. Do not touch [M].
- iostream and locale: libstdc++'s wide-character locale and its shims are about 84 KB (wlocale-inst 38,868, cxx11-wlocale-inst
  19,303, cxx11-shim_facets 13,244, cow-shim_facets 12,963) [M]. They come in with any std::locale. Reserve only: it needs fake
  libstdc++ symbols.
- kaguya: no switch in kaguya/config.hpp makes it much smaller [R]. LuaInterfaceGame.cpp alone is 70 KB, LuaPlayer.cpp 49 KB [M].

### Replacement files, written, compiled and linked, not run (`S/cut/`)
- `s2_main.cpp`: start-up of s25client.cpp without the extras.
- `loop_socket.cpp`: Socket and SocketSet in memory (client and server in one process). `lan_stub.cpp`: LANDiscoveryBase, LANDiscoveryService.
- `lobby_stub.cpp`: a LobbyClient that is never logged in. Keep liblobby's LobbyInterface.cpp, LobbyPlayerInfo.cpp, LobbyServerInfo.cpp.
- `debug_stub.cpp`: DebugInfo. `demangle.cpp`. `convert_sounds.cpp`: writes only the true sample rate in the header, so the mixer must resample.
- `no_screens.cpp`: functions with the mangled constructor names of the ten removed things. They abort, so no menu may lead to them.

### Menu changes (find and replace, each text occurs exactly once; `S/menupatch.py`, compiled and linked: `fin-release` 2,933,936 [M])
- desktops/dskMainMenu.cpp: remove `addTextButton(ID_btMultiplayer, ...)`; remove `WINDOWMANAGER.switchTo(std::make_unique<dskMultiPlayer>());`;
  in msgLeftUp turn `switchTo(std::make_unique<dskTest>()); return true;` into `return false;`.
- desktops/dskSinglePlayer.cpp: remove button 4 "Play Replay" and `toggleWindow(std::make_unique<iwPlayReplay>())`.
- desktops/dskSelectMap.cpp: remove buttons 6 ("Random Map") and 7 ("...").
- desktops/dskGameInterface.cpp: in `case KeyType::F3` remove the iwMapDebug line.
- ingameWindows/iwMainMenu.cpp: remove the iwAIDebug `show` line. Its button 13 (line 92) stays and then does nothing.

### Still undefined after that, for the port to supply
dlopen/dlsym/dlerror/dlclose (replace drivers/DriverWrapper.cpp), 50-odd `glad_gl*` calls (renderer), `readlink` and `fchmod`
(Boost.Filesystem), `nanosleep`. ESP-IDF has `utime`; it has no `lstat` (map it to `stat`, FAT has no links).

## 4. Compiler flags

One file, GamePlayer.cpp, text+rodata+unwind in the object [M]:

| Flags | bytes | |
|---|---:|---|
| -Os | 60,144 | |
| -Oz | 60,144 | no change |
| -Os -fno-asynchronous-unwind-tables, also with -fno-unwind-tables | 60,144 | no change: -fexceptions needs the tables |
| -Os -fjump-tables -ftree-switch-conversion | 60,180 | no gain |
| -Os -fno-threadsafe-statics | 60,100 | no gain |
| -Os -msave-restore | 56,649 | -5.8 % |
| -O2 | 74,818 | +24 % |
| -fno-rtti | does not compile | kaguya/object.hpp uses typeid and dynamic_cast; the engine too |

Whole image [M]: -msave-restore saves 66,480 (3,060,304 to 2,993,824). -O2 on top of it costs: pathfinding/ 7,776;
TerrainRenderer, GameWorldView, ogl/, ArchivItem_Bitmap* 36,704; ai/aijh 17,200; all 47 candidate files 94,928. The list is my guess
of what is hot (`S/logs/o2hot`); replace it with the profile's list. -msave-restore adds a jump per function call: cold files only.

-fno-exceptions: with homm2's `fh_noexcept.h`, 269 of 511 engine objects compile; in those, text falls 15 %, rodata 8 % and the unwind
data to 0, together 37 % [M, objects before linking]. That would be about 700 KB in the image [G]. Not advised: the engine catches
errors to go on (Loader.cpp:302, dskSelectMap.cpp:231 bad maps, Settings.cpp, GameDataLoader.cpp:93, PaletteAnimReader.cpp:53), 242
files need work, and the room is not needed. Keep it as the last reserve.

**A throw is slow.** ESP-IDF registers .eh_frame without a search table (`.eh_frame_hdr` is 0 bytes) and libgcc has only
`linear_search_fdes` [M: nm, readelf]. There are about 15,900 entries in 435 KB. Each stack frame passed is a walk through them: some
milliseconds [G], tens of milliseconds for one throw [G]. The port-game skill saw 70 % of a frame go there in another port. So: no
throw in a game frame or per-file loop. If it shows up in a profile, `--wrap=_Unwind_Find_FDE` with a sorted table in PSRAM (128 KB)
is the cure; it was not tried here.

## 5. The files that do not compile

Reason: on this target uint32_t is `unsigned long`, not `unsigned int`.

**Best fix: no patch.** Compile the engine, Boost and the port's C++ files with
```
-U__UINT32_TYPE__ "-D__UINT32_TYPE__=unsigned int" -U__INT32_TYPE__ -D__INT32_TYPE__=int
```
All 587 files compile from the unmodified sources, and the link has the same undefined symbols as the patched build [M: logs/u32.log,
u32full 3,176,272 against 3,178,960]. It also removes the silent cases (overloads, templates and Lua conversions picked for `long`).
Same size and calling convention, so C calls into ESP-IDF are fine [R]. Rule: every C++ file that shares C++ functions with the engine
needs the flags too, because the names differ (`j` against `m`).

If you do not want that, the find and replace (each occurs exactly once; `S/patch.py`, compiled [M]):

| File | Find | Replace |
|---|---|---|
| libs/s25main/GamePlayer.cpp:1931 | `        uint32_t distance;⏎        std::vector<Direction> route;` | `        unsigned distance;⏎        std::vector<Direction> route;` |
| libs/s25main/ingameWindows/iwStatistics.cpp:336 | `max = std::max(max, stat.data[type][idx]);` | `max = std::max<uint32_t>(max, stat.data[type][idx]);` |
| same, :338 | `min = std::min(min, stat.data[type][idx]);` | `min = std::min<uint32_t>(min, stat.data[type][idx]);` |
| libs/s25main/nodeObjs/noMovable.cpp:165 | `return ((nextPt - curPt) * curTimePassed.count()) / duration.count();` | `return ((nextPt - curPt) * static_cast<int>(curTimePassed.count())) / static_cast<int>(duration.count());` |
| external/libsiedler2/src/ArchivItem_Map.cpp:166 | `std::max(15u, uint32_t(size()))` | `std::max<uint32_t>(15u, size())` |

Not about uint32_t, needed in both cases:
- libutil/libs/common/src/getExecutablePath.cpp:142 (`#error Unsupported plattform!`): leave the file out; own function returns the `/sd/...` path (`S/stub/plat.cpp`).
- libutil/libs/network/src/Socket.cpp (gai_strerror, in6addr_loopback): left out, `loop_socket.cpp`. UPnP_Other.cpp, UPnP_MSVC.cpp: left out.
- libsiedler2/src/OpenMemoryStream.cpp and its header need mmap: `S/shim/OpenMemoryStream.{h,cpp}`, the shim folder first in the
  include path. It reads the file into one block, and Boost.Iostreams goes away.
- Force-included `S/gen/prefix.h`: declares `lstat`.
- Boost.Filesystem sources need `-std=gnu++20` (std::atomic_ref); with gnu++17 they want Boost.Atomic too [M].

## 6. Boost, Lua, bzip2: what to ship

**Boost 1.86.0 (BSL-1.0).** Exact list by `g++ -M` over the reduced build: 1,726 files, 9.47 MB [M] (`S/bd/filesall`; tar.xz of the
first 1,720: 906 KB). Biggest: mpl 260, preprocessor 235, fusion 219, predef 139, type_traits 95, range 55. The build compiled against
only that subset; two files missed headers: s25client.cpp (replaced) and AudioDriverWrapper.cpp, whose six extra files are in `filesall` [M].
- Sources to compile: libs/filesystem/src/{codecvt_error_category,directory,exception,operations,path,path_traits,portability,unique_path,utf8_codecvt_facet}.cpp
  with `-DBOOST_FILESYSTEM_SOURCE -DBOOST_ALL_NO_LIB -I libs/filesystem/src -std=gnu++20`, and
  libs/nowide/src/{console_buffer,cstdio,cstdlib,filebuf,iostream,stat}.cpp. Nowide adds 28 bytes to the image.
- Not needed: iostreams, program_options, locale, system, thread, chrono, regex libraries.
- Ship it as an unchanged copy in `components/boost/` with LICENSE_1_0.txt and the script that makes it (compiler scan, not bcp: bcp is
  not built here). A Boost submodule is no option: the headers alone are 175 MB and the superproject is
  a very large set of nested submodules [M size, G rest]. Make the list again after an engine update.

**Lua 5.3.6 (MIT).** Submodule https://github.com/lua/lua, tag v5.3.6, as tanmatsu-themehospital does with v5.4.7 (`components/lua/CMakeLists.txt`:
all `l*.c` but lua.c, luac.c, ltests.c). `LUA_32BITS` must be a PUBLIC definition of the component: Lua and every engine file must see
the same luaconf.h, or lua_Number has two sizes. All my builds have it. Tag layout not checked here (built from the 5.3.6 tarball).

**bzip2 1.0.8 (bzip2-1.0.6 licence).** Submodule https://sourceware.org/git/bzip2.git, as tanmatsu-devilutionx has it. Compile blocksort,
huffman, crctable, randtable, compress, decompress, bzlib with `-DBZ_NO_STDIO` and supply `bz_internal_error`. Used only by
gameTypes/CompressedData.cpp once Debug.cpp is out.

**Engine.** Submodule s25client at ae98f3f. Nested ones needed: kaguya (BSL-1.0), libendian, liblobby, libsiedler2, libutil, mygettext
(GPL-2.0-or-later), and for data languages and s25maps. Not dev-tools (26 MB), turtle, s25edit (GPL-3.0-or-later), s25update.
Do not use `--recursive`; name them. The app as a whole is GPL-2.0-or-later. The pragma in iwTransport.cpp is not needed with `-w`.

## 7. Recommendation

1. sdkconfig: homm2's, plus `CONFIG_COMPILER_CXX_EXCEPTIONS=y`, RTTI stays on. Keep IDF at -O2 for now; `CONFIG_COMPILER_OPTIMIZATION_SIZE=y` is
   a reserve of about 50 KB. ota_0 3200K in the partition table.
2. Engine: `-w -Os -msave-restore -DNDEBUG -DLUA_32BITS` + the four type flags; -O2 without -msave-restore for profiled files, budget 95 KB.
3. Leave out the files of section 3 and use the replacements. No pax-gfx in main.
4. Reserves, in this order: IDF -Os (50 KB), fewer -O2 files (95 KB), small windows (50 KB), wide locale (84 KB), Lua scripts (325 KB), exceptions (700 KB [G]).
5. The map generator can come back for about 68 KB if the room is there at the end.
6. Fail the build when `application.bin` is over 3,276,800; check `.flash.tdata` + `.flash.tbss` after each link.
