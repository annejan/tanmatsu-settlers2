# Platform layer (no drawing, no sound): Return to the Roots on the Tanmatsu

Marks: **[M]** measured, **[R]** read in the source, **[G]** guessed.
`S` = ~/Projects/ref-settlers2/s25client, `I` = ~/Projects/tanmatsu-template/esp-idf,
`W` = <scratch>/work/platform (my probes, prototypes, builds).
All host runs: x86-64, -O3 host build, Xvfb, Mesa software GL. Nothing here ran on the badge.

## Result in short

- The platform layer can be replaced from outside with four small files and three shim headers. A host build with
  those files plays: AI battle on a free map, and campaign mission II with Lua, save, quit and resume. [M]
- Game client and game server talk over real TCP on localhost, in one process and one thread. [M] An in-process pipe
  (245 lines) replaces it; no lwIP is needed. [M]
- **A trap that is not in the task list: the game slows down when pictures are slow.** At 20 pictures per second the
  unmodified loop runs at half speed, at 10 per second at one eighth. A loop change repairs it (section 4). [M]
- Exceptions: none was thrown in normal play. [M] Off for all but a few files saves 538 KB; a safer mix saves 275 KB. [M]

## 1. Drivers without dlopen

- `S/libs/s25main/drivers/DriverWrapper.h:7,56` has a `boost::dll::shared_library` member;
  `DriverWrapper.cpp:30` loads it, `:131` lists the driver folder. [R]
- `VideoDriverWrapper.h` includes `DriverWrapper.h` by quotes from its own folder, so an include path cannot shadow
  that header. The boost header can be shadowed. [R]
- Recommendation (built and run on the host [M]; compiles for the badge, 3.1 KB [M]):
  - `W/shim/boost/dll/shared_library.hpp`: class with `is_loaded`, `operator bool`, `unload`, `has`, `get<T>(name)`, which
    asks `void* rttrStaticDriverSymbol(const std::string&)`. Put the shim folder before boost **for every file**, because
    the class layout is part of DriverWrapper.
  - `W/port/driver_static.cpp` instead of `DriverWrapper.cpp`: maps `CreateVideoInstance`, `FreeVideoInstance`,
    `CreateAudioInstance`, `FreeAudioInstance` to linked-in functions; `loadDriverList` gives one item per type.
  - Leave out `S/libs/driver/src/DriverInterface.cpp` and `GetDriverName`: two static drivers would define them twice. [R]
- No audio driver gives a warning only; the game goes on. No video driver ends the start. [M]

## 2. Paths and files

What fails on the badge as it is:

| Place | Problem | Cure |
|---|---|---|
| `S/external/libutil/libs/common/src/getExecutablePath.cpp:142` | `#error` [M] | in `W/port/rttr_config.cpp` |
| `S/libs/rttrConfig/src/RttrConfig.cpp:36-83` | wants an existing executable file [R] | same |
| `RttrConfig.cpp:130` | `bfs::current_path(prefix)` = chdir; `I/components/esp_libc/src/realpath.c` returns ENOSYS, so it throws [R] | same |
| `libutil .../System_Other.cpp` | `getUserName()` throws when USER is empty; called for the settings [R] | `setenv` HOME, USER, TMPDIR first |
| `libutil .../tmpFile.cpp:28` | `temp_directory_path()` throws without a valid TMPDIR (replays only) [R] | TMPDIR = `<user>/tmp`, made at start |
| boost `operations.cpp:574, :4341` | no `lstat`, no declared `utime` [M] | force-include `W/fsshim.h` |
| `S/external/libsiedler2/.../OpenMemoryStream.h:12` | `mapped_file_source`, no `sys/mman.h` [R] | shim header, or own file that reads into PSRAM |

- `W/port/rttr_config.cpp` (43 lines) replaces `RttrConfig.cpp` and `getExecutablePath.cpp`: fixed root, map of placeholders,
  no chdir, no environment. Runs on the host from the folder "/" [M]; compiles for the badge, 6 KB [M].
- With `W/fsshim.h`, `operations.cpp` (23 KB), `directory.cpp` (9.7 KB) and `unique_path.cpp` (2.7 KB) compile. [M]
  Before linker garbage collection. The coordinator's trial link does not contain `operations.cpp` (its map has no such
  LOAD line), so the 2,722,298 bytes miss up to 23 KB. [M]
- `operations.o` still wants these at link time: `link`, `symlink`, `readlink`, `statvfs`, `fchmod`, `utime`, `chdir`. [M]
  IDF has `link` and `statvfs` (`esp_libc/src/syscalls.c:84, 153`) and `utime` (`vfs/vfs_calls.c:964`). No `symlink`, `readlink`
  or `fchmod` was found in esp_libc or vfs: give stubs that return -1 with ENOSYS. [R, by grep; not linked]
- Boost picks `readdir_r` only when `sysconf(_SC_THREAD_SAFE_FUNCTIONS)` is not negative; IDF's sysconf returns -1, so it
  takes plain `readdir`. FATFS fills `d_type`, so a listing needs no `stat` per file. [R]
- `chmod` in IDF returns 0, so `bfs::permissions` in `Settings.cpp:529, 581` is harmless. [R]
- `stat("/sd")` works: `vfs_fat_stat` answers for its own root (`I/components/fatfs/vfs/vfs_fat.c:740`). `stat("/")` has no
  VFS and fails. `create_directories` stops at the first existing parent, so it does not get there when /sd is mounted.
  [R, not run] `opendir("/")` is not used by the engine. [R] `opendir("/sd")`: only a user folder one level up would need
  it; nothing in the engine lists it. [R]
- Case: FATFS ignores case. File extensions are lowered before the compare (`ListDir.cpp:23,36`, `libsiedler2.cpp:142`). [R]
  In a start plus battle no engine open failed on the host's case-sensitive file system, 152 paths. [M, `st8.txt`]
- Longest file name on the card: 32 characters; no two names differ only by case. 292 + 389 files, RTTR folder 96 MB. [M]
  Long names (LFN) must be on.
- FATFS `f_rename` gives FR_EXIST when the target exists. [R] Only `Replay.cpp:123` renames over a file; it catches the error.

Layout: `/sd/settlers2/S2` (DATA, GFX), `/sd/settlers2/RTTR`, `/sd/settlers2/user`. The file has `S2_ROOT` as a macro.

Written at start (`S/libs/s25client/s25client.cpp`, initDirectories) [R + M]: folders WORLDS, LOGS, MAPS, REPLAYS, SAVE,
LSTS, screenshots, playlists, PRESETS; one new log file per start; CONFIG.INI; IngameOptions.ini.

## 3. Client, server and sockets

- `ss -tnp` during a lobby: LISTEN 0.0.0.0:3665 and both ends of 127.0.0.1 in the same pid. [M]
- `strace`: listen, a second non-blocking socket, connect, accept, then 5 `pselect6` with zero timeout per main-loop turn. [M]
  Sources: `GameClient.cpp:163-200` (2), `GameServer.cpp:642, 823, 859` (3). [R]
- The engine starts no thread. The 5 threads seen were all made by Mesa. [M, `W/probe.so`]
- lwIP route: needs LWIP_NETIF_LOOPBACK, a started TCP/IP task, internal RAM, own `gai_strerror` (`Socket.cpp:71` [M]).
  Client and server are one thread with blocking sends; a message bigger than the free send and receive windows would hang.
  Messages can be up to 64 KB. [R; the hang is G]
- Recommendation: `W/port/pipe_socket.cpp` instead of libutil `network/src/Socket.cpp` and `SocketSet.cpp`:
  - table of 8 ends; `connect` works only for "localhost" to a listening end; `send` appends to the vector of the other end;
    `recv(block=false)` is a peek; `select(0)` = readable, closed or pending; UDP `create` returns false (no LAN search).
  - Leave out `UPnP_*.cpp`. The headers still want the types in `netinet/in.h` and `sys/socket.h`: use lwIP's headers only.
  - Compiled for the badge: 13.3 KB, no undefined lwIP or socket symbol. [M]
  - Host: `ss` shows no socket, `strace` no AF_INET call; AI battle and campaign run. [M]
- LAN and internet play are lost, which is right for a first release. The lobby code (`external/liblobby`) can stay linked;
  its connect fails at once.

## 4. Main loop, time, threads, locale, log, signals

**Loop speed.** `GameManager::run()` (`S/libs/s25main/GameManager.cpp:106-107`) calls `GAMECLIENT.run()` and
`GAMESERVER.run()` once per picture. The network frame is 1 GF long in a local game (`GameServer.cpp:562, 584`), so every
GF needs a round trip: client command, server "done", client GF. And `executeGameFrame` runs one GF per call at most. [R]

`W/sp.sh <framerate>`: count of `>>> NMS_NWF_DONE` in the log over 15 s, 2 AIs on OMAP00, normal speed (goal 300):

| Frame limit | Loop as it is | Client + server turned 6 times per picture |
|---|---|---|
| 60 | 300 | - |
| 30 | 150 | - |
| 20 | 150 | 300 |
| 10 | 38 | 300 |

All [M]. The cure is a find-and-replace copy of `GameManager.cpp` (`W/port/GameManager_patched.cpp`) with one loop of 6. On
the badge, add a time limit: stop after about 40 ms of game work, so that a slow GF does not starve the picture. [G]

- FrameLimiter (`FrameCounter.cpp:95-120`) sleeps with `nanosleep`. The trial link has it undefined [M], and IDF 6.0.2's
  esp_libc source has no `nanosleep` [R]. Give one that calls `usleep`. `usleep` busy-waits below one tick, so
  CONFIG_FREERTOS_HZ=1000. [R] `framerate=0` means vsync: then the port's own `swapBuffers` must pace.
- Clocks: `steady_clock` everywhere, in 64-bit nanoseconds; `high_resolution_clock` once, for the seed
  (`GameServer.cpp:540`). `getTickCount` comes from the video driver: return `esp_timer_get_time() / 1000`. [R]
- No `std::thread`, mutex, atomic or `thread_local` in the engine sources. [R, grep] The trial ELF has no .tdata/.tbss. [M]
  So sound work on core 1 needs its own lock; the engine has none.
- `std::random_device`: 4 places (`helpers/random.h:56`, `ai/random.cpp:11`, `Playlist.cpp:39`, `strFuncs.cpp:46`). [R]
  IDF has `getentropy`. [R] The device and an mt19937 live on the stack, about 2.5 KB each. [M, frame sizes]
- Locale: `boost::locale` is only used on Windows. `LocaleHelper` takes `std::locale("")`. Replace `LocaleHelper.cpp` by a file
  that returns true, and do not set LANG. mygettext reads LC_ALL, LC_CTYPE, LANG; choose the language in CONFIG.INI. [R]
- Log: `FileWriter` writes and flushes each line. In 25-30 s of play: 1,276 writes, 42,682 bytes; in an
  earlier run 1,222 of 1,412 lines (87 %) were the two `NMS_NWF_DONE` lines per GF. [M, `W/cntw.py st8.txt`] About 40 small SD writes per second. Replace libutil
  `log/src/FileWriter.cpp`: drop lines with `NMS_NWF_DONE`, flush once per second or on an error line. stdout text has
  colour escape codes; send it to the console as it is or drop them.
- Replay: each game records one. Same run: 573 writes, 41,331 bytes and **1,460 seeks** (`updateLastGF`, `Replay.cpp:375`,
  2 seeks per GF), each with a flush. [M] Turn it off: `Replay::startRecording` returning false makes the game go on
  without a replay (`GameClient.cpp:1450`). [R] Use a find-and-replace copy or `--wrap` on the mangled name.
- Signals: `s25client.cpp` sets SIGINT, SIGPIPE, SIGALRM and SIGSEGV; the SIGSEGV handler throws. `sigaction` and `signal`
  are undefined in the trial link. [M] Leave `s25client.cpp`, `commands.cpp` and `SignalHandler.cpp` out; use the badge's
  crash log. `Debug.cpp` (about line 151) can send debug data to debug.rttr.info: replace it by an empty DebugInfo. [R]
- Own main, order from `s25client.cpp` [R]: LocaleHelper::init; RTTRCONFIG.init; make folders; open LOG;
  `srand(esp_random())`; GameManager in `SetGlobalInstanceWrapper`; `libsiedler2::setAllocator(new GlAllocator())`;
  `GameManager::start()`; `while(gameManager.run())`; `stop()`. No program_options.

## 5. Static initialisers and stack

- 50 constructors in `.init_array` (200 bytes). [M] About 25 are the same unit: the string array `LOAD_SCREENS`
  (`files.h:87`), a copy of 504 bytes bss per including file, 27 in all, about 13.6 KB of bss. [M]
  A patched copy of `files.h` with `inline const` leaves one.
- Others: WARE_NAMES, JOB_NAMES, Settings, LAN_DISCOVERY_CFG, the libsiedler2 allocator, libstdc++'s exception pool. [R]
  They open no file, start no thread, call no driver. No order need between them was found; singletons are lazy. [R]
- They run in IDF before the scheduler (`I/components/esp_system/startup.c:181`), after core init, on the small startup
  stack. The largest frame seen in those I looked at is 528 bytes. [M] That fits. [G]
- Stack of the main task, host, painted stack (`W/probe.so`): 43,264 bytes for menu, campaign, save and load, Mesa
  included; 17,144 bytes for `ai-battle`, 60,000 GF, 2 AIs, with a save. [M]
- Badge frames (`W/frames.txt`): map generator `createPlayers` 11.9 KB, `createRandString` 5.1 KB, two others above 4 KB, Lua
  string functions about 2 KB. [M] Recommendation: game task with 128 KB of stack in PSRAM; measure with
  `uxTaskGetStackHighWaterMark` and shrink. A task with a PSRAM stack must not touch flash or NVS (homm2 NOTES). [R]

## 6. Exceptions

- `W/probe.so` counts `__cxa_throw`: 0 in campaign, save, quit and load; 0 in 60,000 GF of AI battle; exactly 1 at the first
  start without CONFIG.INI (`Settings::load`, caught, defaults written). [M]
- Exceptions as control flow, by reading:
  - missing or old INI (`Settings.cpp:366, 411`); missing campaign or archive files; damaged saves;
  - **end of a replay**: `Replay::readGF` (`Replay.cpp:355`) throws at the normal end;
  - Lua errors: `GameClient::executeGameFrame`, `dskGameLobby::setActive`, campaign list; kaguya `type.hpp:250` uses throw and
    catch for optional arguments, `native_function.hpp:687-697` turns C++ exceptions into Lua errors;
  - text to number (`helpers/strUtils.h:22`) in typed input.
- Test: whole engine with `-fno-exceptions` and a macro header (`W/nx/noexcept.h`: `throw` becomes a noreturn call, `catch`
  becomes `if(false)`), on a sed copy of the sources. 306 files, 283 compiled in the full run; 2 more after a header fix, 2 from an earlier test. [M]
  Left over: 12 libsiedler2 files (boost::iostreams templates; the shim of section 2 may remove that cause), and files that
  also fail with exceptions on, for other reasons.
- Trial link of the same object list (`W/l_*`, text + rodata + eh_frame + gcc_except_table):

| Variant | Bytes | Saved |
|---|---|---|
| all with exceptions | 2,718,214 | - |
| mix: 201 files without (all files that name kaguya or Lua, saves, replay, settings, loader, GameClient, GameServer, libsiedler2, libutil keep them) | 2,443,002 | 275,212 |
| 287 objects without | 2,180,302 | 537,912 |

  All [M]. Only size was measured: **neither no-exception variant was run.**
- Recommendation: start with exceptions **on**. The image limit decides: if IDF, BSP, drawing and sound do not fit beside
  2.72 MB, take the mix. In the mix an exception must not pass through a file built without tables: it ends in
  `std::terminate`. A `popEnum` range error from a damaged save, caught in
  `GameClient.cpp:766` round `startGame`, passes `GameWorld` and building files on its way, so a damaged save would crash the game instead of showing a message. [R/G]

## 7. Saves, settings, campaign, open files

- Settings: two INI files, whole-file rewrite at start, at exit and from the options window. [R] Ship or write a first
  CONFIG.INI with `version=13`, `submit_debug_data=2`, `use_upnp=0`, the screen size, a frame limit, and `[driver] video=` with the
  name of the port's driver. Value 0 shows a question at the first menu; 1 sends; 2 asks only at a crash, and that question
  exists only on Windows (`Settings.h:42`, `dskMainMenu.cpp:53`, `s25client.cpp:143`). [R]
- Save: direct write to `SAVE/<name>.sav` by `boost::nowide::fopen`, no temporary file. 32,177 bytes for a young mission. [M]
  A power cut during a save loses it; autosave overwrites its own file. Autosave is off by default (interval 0). [M]
- Hosting any game copies the map and its Lua to `<USERDATA>/MAPS` first (`GameClient::hostGame`). [M] Those copies stay. [M]
- Campaign (`dskCampaignSelection.cpp:205-265`): lists `RTTR/campaigns/*` and the user's folder, runs each `campaign.lua`, then
  opens the header of each map and checks for each mission's Lua. Maps: `S2/DATA/MAPS/MISS200-209.WLD` (roman) and
  `S2/DATA/MAPS2` (world). [R] Mission MISS201 with Lua started and was saved and resumed. [M]
- `GameDataLoader` checks by string search that an include lies under its base path, so the root must always be spelled
  the same way. The fixed root does that. [R]
- Files open at once: 3 at most in menu, campaign, save and load; 235 opens. In play the log and the replay stay open. [M]
  Directory iterators come on top. `max_files = 8` is enough with sound streaming. [G]

## What to build, by file

| Leave out | Put in |
|---|---|
| libutil `Socket.cpp`, `SocketSet.cpp`, `UPnP_*.cpp` | `W/port/pipe_socket.cpp` |
| `DriverWrapper.cpp`, `DriverInterface.cpp` | `W/port/driver_static.cpp` + dll shim |
| `RttrConfig.cpp`, `getExecutablePath.cpp` | `W/port/rttr_config.cpp` |
| `GameManager.cpp` | find-and-replace copy, loop of client and server |
| `Replay.cpp` | find-and-replace copy, `startRecording` returns false |
| `FileWriter.cpp`, `LocaleHelper.cpp`, `Debug.cpp`, `SignalHandler.cpp` | small own files (not written yet) |
| `s25client.cpp`, `commands.cpp` | own main (not written yet) |
| `OpenMemoryStream` | shim for `mapped_file_source` (not written yet) |

`W` is a scratch folder: copy `W/port`, `W/shim`, `W/fsshim.h` and, if wanted, `W/nx/noexcept.h` into the port before it is cleared.

## Not checked

- Nothing ran on the badge: SD speed, stack use on RISC-V, IDF's file layer under boost::filesystem.
- `gettext` with a language other than English; replays; multiplayer; LAN.
- 6 turns per picture was tried only on the fast host. If one GF takes more than 50 ms on the badge, the game is slow anyway.
