# Screen and input at 800x480 (key: ui)

Marks: [M] measured on the host variant, [R] read in the source, [G] guessed.
Paths without a root are under `~/Projects/ref-settlers2/s25client/libs/s25main/` (upstream ae98f3f).
Screenshots: `<scratch>/reports/ui/`.
`ui/ui-fixes.py` there is the tested find-and-replace list (source of truth for the edits below).

## Verdict

The game is playable at 800x480 at GUI scale 100 %. One constant opens it. Two modal windows then trap the player,
one window hides "End game", and six more need small edits. A set of exact find-and-replace edits in 14 files fixes
them all; I built it and looked at it. No layout has to be rewritten.

## How it was tested

- Host binary relinked from the reference host's objects with private copies of 3 files
  (`VideoDriverWrapper.{h,cpp}`, `Settings.cpp`, `WindowManager.cpp`), `MinWindowSize{800, 480}`. Script:
  `scratchpad/work/ui/build.sh`; binaries in `work/ui/prefix/bin/`: `s25client-min480` (only the constant),
  `s25client-fix` (all edits), `s25client-bigfont` (all edits and the font change).
- `Xvfb :183 -screen 0 800x480x24`, xdotool, Mesa llvmpipe, HOME and `RTTR_USERDATA_DIR` in `work/ui/home`.
- `WindowManager::draw` in the private copy dumps every control's rectangle on request and flags what leaves the screen.
  "px" numbers below come from those dumps.
- Host notes. `framerate=0` (vsync) dies with `GLXBadContextTag` in Xvfb; `framerate=60` works.
  "Hosting of game not possible" came up in some single-player starts while the config used the default port 3665, and
  went away for 3 of 4 missions with port 3783 (mission VII still failed, cause not found). Single player opens a
  local TCP server: the port must keep that working or replace it (network area).
- Mistake to report: my first starts used display :77, which belonged to another agent. My game client connected to it
  twice and died within seconds, and I ran one 1-pixel `mousemove_relative` there. I killed only my own processes.

## The limit itself

| Place | What | Needed |
|---|---|---|
| `drivers/VideoDriverWrapper.h:116` | `MinWindowSize{800, 600}` | `{800, 480}`. Used in `VideoDriverWrapper.cpp:440,482,483`, `WindowManager.cpp:416`, `Settings.cpp:99-105` [R] |
| `RescaleWindowProp.h` | desktops are designed for 800x600 and scaled per axis | nothing. y becomes 0.8 [R, M] |
| `libs/driver/src/VideoDriver.cpp:124` | max GUI scale from 800x600 | nothing. Range is 100..100 % [R]; "Auto (100%)" in 04 [M] |

Header trap: the constant is in a header, so either shadow the header (put the patched copy first on the include path
AND compile the three users from patched copies, because `#include "drivers/..."` finds the file next to the includer
first), or patch the three .cpp files. I did the first. [M]

## Desktops (all scale; buttons 22 px become 17 px high, rows 30 become 24)

| Screen | Result at 800x480 [M unless marked] |
|---|---|
| Main menu, single player | The logo is not scaled: it covers y 20..157 and hides the left half of the first button ("Singleplayer", "Resume last game", y 144..161). The button still works where it is visible. Multiplayer and Direct IP use the same logo position [R] |
| Options: 3 tabs | Fits, nothing overlaps. Long map-scroll-mode text is clipped by its box, as in upstream [G] |
| Campaign selection | Fits. Title and description columns are clipped ("Roman campaig") |
| World campaign map | Fits (map 541x406). "Start" (y 424..440) and "Back" (441..457) are 1 px apart |
| Roman mission list | Fits, 10 rows |
| Map selection | Fits, 21 map rows. The long absolute map path runs off the right edge |
| Lobby, 2 and 7 players | Fits |
| Credits | Fits (one page seen) |
| LAN, internet lobby, loader | Scaled, largest y 600 -> 480 [R], not looked at |

## Windows: these do NOT scale (`setScale(false)`, fixed pixels)

Too tall (needs an edit):

| Window | Size | What happens at 480 |
|---|---|---|
| `iwAddons.cpp:40` | 700x530 | **Trap.** Apply/Abort at y 490..512, off screen. Modal with `CloseBehavior::Custom`: Esc and dragging do not get out [M], nor does a right click [R]. Reached from Options and from the lobby |
| `iwMapGenerator.cpp:22` | 270x520 | **Trap.** Back/Apply at y 480..500, same behaviour [M: Esc does nothing] |
| `iwOptionsWindow.cpp:52` (F12, or m then the bottom button) | 300x525 | "End game" at y 483..507 is invisible, "Surrender" is half cut. Alt+Q still ends the game |
| `iwBuildingProductivities.cpp:60` | 400x485 with default addons; 30 types = 590 [R] | top 5 px cut |
| `iwBuildings.cpp:73` | 190x472 (31 types); 520 with 33..36 types, 568 with 37..38 [R] | fits by default; the wine/leather/charburner addons overflow |
| `iwDiplomacy.cpp:45` | 75 + 70 per player: 6 players 495, 7 = 565, 8 = 635 [R] | last players cut |
| `iwMissionStatement.cpp:14` | grows with the text; Roman mission I = 499 [M], the other eight seen 345..443 | title cut by 19 px, "Continue" stays visible |
| `iwAIDebug.cpp:75` | 280x515 [R] | debug addon only |
| Drop-down lists (`ctrlComboBox`) | open downwards always | Save window: "Auto-Save every" list y 429..517, lower half off screen [M] |

Fits: iwTextfile 480 (keyboard layout, readme), iwHelp max 15 lines [R], iwBuildings 472, iwTools 432, iwSave 430,
iwWares/iwHQ/iwInventory 416/416/376, iwStatistics 336, iwTransport 333, iwMilitary 330, iwMusicPlayer 330,
iwDistribution 312, iwMerchandiseStatistics 310, iwObservate max 310 [R], iwBuildOrder 300 [R], iwPostWindow 295,
iwMainMenu 286, iwEconomicProgress 275 [R: 7 goods], iwAction 138..258, iwSettings 254, iwShip 238,
iwMinimap 180x222 (small map; the extended size was not tried), iwBuilding/iwBuildingSite/iwMilitaryBuilding 194,
iwTrade 194 [R], iwMsgbox 140+, iwRoadWindow 100 [R], iwEndgame 100.

In play: HQ window, build window with all three tabs, building site, finished mill, flag window and road building all
fit and work [M: w-hq, w-build, w-build-house, w-site, building-mill, w-siteflag, w-roadmode, w-road2]. The bottom
button bar (resource 29) is hidden by tall windows only.
A nuisance, not a cut: a window that touches the bottom edge stays glued to it when it changes height
(`IngameWindow::setIwSize`, `IngameWindow.cpp:93`). The build window goes from 222 to 258 px when the "house" tab opens,
so all its tabs move up 36 px under the pointer. I built a mill by accident this way. At 480 px more clicks are near the
bottom edge. Optional: in `iwAction` place the window at open so that 258 px fit.

## Tested edits (exact counts asserted by ui-fixes.py; result seen on screen)

| File | Find -> replace | After [M] |
|---|---|---|
| `ingameWindows/iwAddons.cpp` | `Extent(700, 530)` -> `Extent(700, 480)` | 10 rows, all buttons visible, Abort closes (fix-02). Layout uses `getSize()` |
| `ingameWindows/iwAIDebug.cpp` | `Extent(280, 515)` -> `Extent(280, 480)` | compiled, not opened |
| `ingameWindows/iwMapGenerator.cpp` | `Extent(270, 520)` -> `Extent(270, 472)`; 12x `curPos.y += 30;` -> `+= 26;` | buttons y 436..456 (fix-03) |
| `ingameWindows/iwOptionsWindow.cpp` | `Extent(300, 525)` -> `(300, 476)`; `textSpacing = 17` -> `14`; 2x `curPos.y += 3 + imageButtonSize.y / 2;` -> `curPos.y += 3;` | "End game" y 436..460 (fix-08) |
| `ingameWindows/iwBuildings.cpp` | 4 columns -> 6 (7 patterns, see script) | 376 px; 38 types = 424 [R] (fix-05) |
| `ingameWindows/iwBuildingProductivities.cpp` | `distance_y = 35` -> `28` | 394 px; 30 types = 478 [R] (fix-06) |
| `ingameWindows/iwDiplomacy.cpp` | `CELL_HEIGHT = 60` -> `46`, `SPACE_HEIGHT = 10` -> `3`, `btSize(40, 40)` -> `(40, 32)`, 2x `btSize.y + 4)` -> `+ 1)` | 7 players 418 px; 8 = 467 [R] (fix-07) |
| `ingameWindows/iwMissionStatement.cpp` | `Extent(640, 480)` -> `(760, 480)`; clamp `text->resize(...)` to the free height | 581x480 with a scroll bar (fix-10). The bar costs 20 px of width, so some lines wrap one word: add 20 to the text width |
| `controls/ctrlComboBox.cpp` | `showList()`: open upwards when the list would leave the screen; `getFullDrawRect()`: take min(top) and max(bottom) | "5 min" picked from the upward list (fix-09) |
| `desktops/dskMainMenu.cpp`, `dskSinglePlayer.cpp`, `dskMultiPlayer.cpp`, `dskDirectIP.cpp` | logo `DrawPoint(20, 20)` -> `DrawPoint(20, 0)` | logo ends above the first button (fix-01; the last two not opened) |

Also: the options pages for window size, VBO, shared textures, GUI scale and drivers are useless on the badge. Leave
them; the driver returns one mode from `listVideoModes()`. Alt+Enter calls `resizeScreen()`: make that a no-op.

## Input: what the engine expects

The port writes its own `IVideoDriver` (subclass `VideoDriver` in `libs/driver`) in place of
`extras/videoDrivers/SDL2/VideoSDL2.cpp`. Its `messageLoop()` calls `CallBack->msgLeftDown/Up`, `msgRightDown/Up`,
`msgMiddle*`, `msgWheelUp/Down`, `msgMouseMove`, `msgKeyDown`. There is no key-up message. [R]

Rules read in `VideoSDL2.cpp:280-420`:
- Text keys must arrive as `KeyType::Char` with the shifted character: `Z` and `z` differ, `+` is Shift+`=`. Take `.ascii`
  or a US table with the shift state.
- Space must arrive as `Char ' '`, not only as `KeyType::Space`: `dskGameInterface.cpp` tests `ke.c`, and `KeyType::Space` has c = 0.
- Ctrl/Alt + letter arrives as `Char` with the lower-case letter and the flag set.
- `getModKeyState()` must return the live Ctrl state (Ctrl + left click scrolls the map).
- `setMousePos()` must really move the pointer and `mouse_xy.pos`. It is used by map scrolling, the action window, road window,
  message boxes and window dragging (`dskGameInterface.cpp:699,775`, `iwAction.cpp:363,437`, `iwRoadWindow.cpp:32,52`, `iwMsgbox.cpp:91`).
- Key repeat: the arrow keys scroll 30 px for each `msgKeyDown`, so the driver must repeat held keys. The BSP does not repeat.
- Double click: two left-ups within 500 ms at exactly the same pixel (`MouseCoords.h:25`, `WindowManager.cpp:298`). Used in
  lists, tables, title bars. Leave `num_tfingers` at 0, or the touch rules apply.

### Every shortcut in play

`dskGameInterface.cpp:806-956` and window handlers [R; those with * were pressed M]:

| Key | Action |
|---|---|
| Arrows* | scroll 30 px |
| Space* | construction aid on/off |
| m* / l* / n* / i | main selection / minimap / post office / stock |
| h* / b | go to HQ / last position |
| c* / s* | building names / productivity |
| z*, Shift+z, Ctrl+z* | zoom in, zoom out, 100 % |
| p, v*, +*, - | pause, speed cycle, faster, slower |
| Return* | chat |
| j* | skip game frames |
| 1..8, d | change player (replay, or dummy AI); fog of war (replay) |
| F2* / F3* | save / map debug |
| F8* F9 F10* F11* F12 | keyboard layout, readme, settings, music player, game menu |
| Alt+Q* / Alt+W, Esc (Esc pressed) | end-game dialog / close the top window |
| Print, Alt+Enter | screenshot, full screen (WindowManager) |
| F6, F7, Alt+F7, Ctrl+Shift+F1..F9 | cheats, only after the cheat code (`CheatCommandTracker.cpp`, `Cheats.cpp:33,86`) |
| Post window: Del, g, +, - | delete, go to, next, previous |
| Tables: Up, Down; edit fields: Left, Right, Home, End, Del, Backspace, Return | selection and text |

F1, F4 and F5 have no function in play. Menus and buttons have no keyboard focus: everything else needs the pointer. [R]

### Mouse [M: right drag, wheel, clicks]

- Left: select, open the action or building window, buttons. Click the road start, then the flag: the path is found by the engine.
- Right on a window: close it. Right drag on the map: scroll. Default mode `ScrollOpposite`: each move is doubled and the
  pointer is warped back to the start. I measured 5 x 10 px = 100 px of map, with the pointer still at its start.
  `GrabAndDrag` (Options) needs no warp.
- Wheel on the map: zoom 3 % per notch (0.5 to 3.0); in lists and combo boxes: scroll. Middle drag: move a window.
- I found no code that scrolls when the pointer is at the screen edge [R].

## Proposed key map (as tanmatsu-homm2 `components/fheroes2/port/sdl2_events.c`)

| Badge key | Sends |
|---|---|
| Arrows | move the pointer: time based, 2 then 5, 9, 14 px per 16 ms (homm2 `move_pointer()`) |
| Left space / right space | left / right mouse button (press and release; hold works) |
| Right space held + arrows | scroll the map (falls out of the two rows above, with a working `setMousePos()`) |
| Middle space | `Char ' '`: construction aid, or a space in a text field |
| Fn + arrows | the arrow keys with repeat (400 ms, then every 50 ms): scroll the map, table rows, text cursor |
| Letters, digits, punctuation, Shift, Ctrl, Alt | as on a US keyboard |
| Esc, Return, Tab, Backspace | same |
| F1 | frame rate on screen (free in the game) |
| F2, F3 | save, map debug |
| F4 | free: toggle map scrolling mode, or use for zoom out |
| F5 | F12: game menu. Most used of the unreachable keys |
| F6 | F10 settings, or leave unused. Do not send F6 |
| Fn + F1..F6 | F7..F12 (homm2 pattern) |
| Fn + Backspace | Delete (post office) |
| Fn + up/down spaces, optional | Fn + left space = middle button (move a window) |
| Volume keys | speaker volume, not sent to the game |
| Power button | first press: iwEndgame/quit path so that settings are saved; second press: leave |
| USB mouse | `badge_hid_take_state()`, buttons 0/1/2, wheel, relative motion added to the same pointer |
| USB keyboard | same table; its space bar must map to `Char ' '` |

Take over from homm2: the drain task, release-what-was-pressed for Fn pairs, latched mouse clicks. Do not take its
"arrow keys start as pointer" state without this change: reset the pointer to the position given to `setMousePos()`.

## Fonts and readability

| Font | Line height [M] | Capital height [M] | On the panel |
|---|---|---|---|
| Small | 11 px | about 6 px, capitals only | about 0.65 mm, hard to read |
| Normal | 14 px | about 10 px | about 1.1 mm, readable |
| Large | 17 px | about 12 px | fine |

The mm values assume a 3.97 inch panel (235 dpi) [G]. Small is used in 20 .cpp files: percent bars, stock counts, building names
and productivity on the map, soldiers, post count, statistics.
Tested change: in `Loader.cpp:112` return the Normal font for `FontSize::Small`. Distribution, tools, stock and map names stay in
their boxes and are clearly better to read (`bigfont-trial.png`) [M]. Not looked at: statistics, warehouse pages, save path, pact times.
Zoom (z) enlarges the map, not the windows. GUI scale cannot go above 100 % at this size.

## What is not covered

Other languages (longer texts), the extended minimap, iwTrade, temple, harbor and trade windows, multiplayer screens, a real
badge panel. Speed of any of this on the P4 is another area.
