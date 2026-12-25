# The Settlers II for Tanmatsu

The Settlers II (Blue Byte, 1996) on
[Return to the Roots](https://github.com/Return-To-The-Roots/s25client), for
the [Tanmatsu](https://tanmatsu.cloud) badge (ESP32-P4, 32 MB PSRAM, 800x480,
no GPU). Return to the Roots is a free engine for the game. It needs the data
of the original game.

**Status: it runs on the badge.** In the first playtest by a person
(2026-12-25) the music, the sounds, a USB mouse and the keyboard of the badge
worked, and the screen did not flash. Scripts on the badge have gone through
the menus, started the first Roman mission, played for some minutes, saved and
loaded. Measured there:

| | Thor's Island, 64x64, one easy computer player | Through the Desert, 240x192, six |
|---|---|---|
| pictures a second | 27 to 30 (first build) | 30 (the limit) |
| loading the map | 5 seconds | 11 seconds |
| saving | not measured | 1.5 seconds |
| free PSRAM in the game | 20.8 MB | 6.7 MB |

The game reaches its menu in 6 seconds. The menus make 14 to 30 pictures a
second.

Not tried yet: a whole mission, long games.

You need your own copy of the game. The app and this repository contain no
game data. Version 0.1.0 is on its way to the badge's app store
([pull request](https://github.com/Nicolai-Electronics/app-repository/pull/364)).

## Game data

The app looks for its files in the folder `/settlers2` on the SD card. It
needs two sets: the data of the game, and the files of Return to the Roots.
Make them as three archives on your computer. The app unpacks every `.tgz`
file in that folder at its next start, which took 53 seconds, and then
renames it to `.tgz.done`. You can delete those.

You need this repository with its submodules (see [Build](#build)), Python 3
with Pillow, `msgfmt` from gettext, and `innoextract` for the GOG installer.
Work in the folder `gamedata` of the repository, which git ignores:

```
mkdir -p gamedata && cd gamedata
```

1. **The game.** Take the folders `DATA` and `GFX` of The Settlers II Gold
   Edition. Tested with the GOG release 1.51, in English; other editions are
   not tested.

   ```
   mkdir S2
   innoextract -d S2 -I DATA -I GFX /path/to/setup_the_settlers_2_gold_*.exe
   tar --format=ustar -czf s2data.tgz S2/DATA S2/GFX
   ```

   With an installed game, copy its `DATA` and `GFX` to `S2` instead.

2. **Return to the Roots:** its pictures, fonts, translations, campaigns and
   music. `tools/make-data.py` makes `rttr.tgz` and `music.tgz` from the
   engine's submodule. It makes the pictures and the font smaller for the
   badge, so use these archives and not the files of a PC version.

   ```
   client=../components/s25rttr/s25client
   git -C $client submodule update --init external/languages
   cp -r $client/data/RTTR RTTR
   mkdir RTTR/languages
   for f in $client/external/languages/rttr-*.po; do
       msgfmt -o RTTR/languages/$(basename $f .po).mo $f
   done
   python3 ../tools/make-data.py RTTR
   ```

   Without the translations the last line is enough, without `RTTR`. The game
   is then in English only. That has not been tried on a badge.

3. **Copy the three archives to `/settlers2` on the card**, with a card
   reader, or over USB with the launcher in BadgeLink mode:

   ```
   cd ..
   make badgelink                  # get the badgelink tool, once
   cd badgelink/tools
   ./badgelink.sh fs mkdir /sd/settlers2
   ./badgelink.sh fs upload /sd/settlers2/s2data.tgz /full/path/to/s2data.tgz
   ./badgelink.sh fs upload /sd/settlers2/rttr.tgz /full/path/to/rttr.tgz
   ./badgelink.sh fs upload /sd/settlers2/music.tgz /full/path/to/music.tgz
   ```

   The app makes the folder at its first start. When it is there already,
   leave out `fs mkdir`: it fails then.

| Archive | Size | Unpacked |
|---|---|---|
| `s2data.tgz` | 12 MB | 37 MB, in `/settlers2/S2` |
| `rttr.tgz` | 2 MB | 6 MB, in `/settlers2/RTTR` |
| `music.tgz` | 14 MB | 15 MB, in `/settlers2/RTTR/MUSIC` |

Do not pass these archives on. `s2data.tgz` is the game. The other two also
have parts of it in them: the music is a recording of the game's own music,
and the Roman campaign has the game's texts. [LICENSE](LICENSE) says what is
known about each part.

Settings, savegames and logs go into `/settlers2/user`.

## Controls

These come from the source (`components/s25rttr/port/badge/s2_keys.cpp`,
`s2_input.cpp`). The keyboard and a USB mouse work on the badge. Not every key
in these tables was tried.

| Key | Does |
|---|---|
| Arrows | move the pointer, faster while held |
| Left space bar | left mouse button |
| Right space bar | right mouse button (hold it and move: scroll the map) |
| Fn + left space bar | middle mouse button |
| Middle space bar | Space: building help on or off |
| Fn + arrows | arrow keys: scroll the map |
| Esc | close the window |
| Enter | the chat window |
| Backspace, Fn + Backspace | Backspace, Delete |
| F1 | show the pictures a second |
| F2 | save the game |
| F5, F6 | F12 (in a game: sound, save, end the game), F10 (settings) |
| Fn + F1 to F6 | F7 to F12: F8 the list of keys, F9 the readme, F11 the music |
| Volume keys | volume |
| Power button | in a game: ask, and press again within 10 seconds to leave without saving; in a menu: leave |

A second press of the power button while the game does not answer goes back
to the launcher at once, without saving.

The letters are the engine's:

| Key | Does | Key | Does |
|---|---|---|---|
| M | main window | N | messages |
| L | map | I | stock |
| C | names of the buildings | S | how well they work |
| H | go to the headquarters | B | go back to the last place |
| P | pause | V, + and - | speed of the game |
| J | skip time | Alt + Q | leave the game |

A USB mouse or a USB keyboard goes on the USB-A port. The wheel does not zoom.

## Limits

- The zoom is always 1.
- Not in this app: network games, the lobby, replays, the random map
  generator, and the maps that come with Return to the Roots. The map tabs
  for them are empty; "Old maps" has the maps of the game.
- Memory limits large games. 240x192 with six easy computer players left 6.7 MB
  free at the start and 6.2 MB after 11 minutes of game time. A save needs about
  3 MB for a moment; without it the save fails with a message. Hours of play with
  harder computer players are not tested on the badge.

## Build

It needs ESP-IDF v6.0.2. The Makefile finds an install made with Espressif's
installation manager (EIM) by itself. For one made with `install.sh`, write
two files, as below: the place of ESP-IDF and the place of its tools.

```
git clone https://github.com/annejan/tanmatsu-settlers2
cd tanmatsu-settlers2
git submodule update --init
git -C components/s25rttr/s25client submodule update --init \
    external/kaguya external/libendian external/liblobby \
    external/libsiedler2 external/libutil external/mygettext
echo /path/to/esp-idf > .IDF_PATH          # not with EIM
echo "$HOME/.espressif" > .IDF_TOOLS_PATH  # not with EIM
make build DEVICE=tanmatsu       # build/tanmatsu/application.bin
```

To install, put the launcher in BadgeLink mode:

```
make badgelink                   # get the badgelink tool, once
make install DEVICE=tanmatsu     # the app, over USB
make run DEVICE=tanmatsu         # start it
```

Never flash a Tanmatsu over a serial port: that writes over its launcher. The
Makefile refuses `make flash`. The app takes 2.9 to 3.1 MB of AppFS. When
AppFS is full, the upload fails and an older copy of the app is gone:
`badgelink.sh appfs usage` shows the room.

`make build RELEASE=1` makes the release build, without log and console, in
`build/tanmatsu-release`. The debug build writes `settlers2-log.txt` and, when
you leave the game, `settlers2-profile.bin` in `/settlers2`. When nobody
presses a key, it goes back to the launcher after 300 seconds, so that an
unattended badge can be reached again. It can also play a test script
(`tools/badge-tests`).

## How it works

- Upstream stays unchanged, as a git submodule. At configure time
  `components/s25rttr/overlay.py` makes a copy of the engine, applies the
  edits in `patches/` and lays the files of `port/overlay/` over it. An edit
  that does not fit stops the build.
- `port/render` and `port/terrain` draw the game without OpenGL: sprites as
  runs of 8-bit pixels, the terrain through a cached picture, all into one
  800x480 picture of 16-bit colours.
- `port/platform` has what the engine expects of an operating system, the
  unpacker, and a pipe in place of the network between the game's own client
  and server.
- `port/audio` plays the music from the card on the second core.
- `port/badge` is the part for this badge: screen, keys, mouse, start and end.
- `host/` builds the same engine and port for a PC, for tests.

[NOTES.md](NOTES.md) has the decisions, the builds and the measurements.
[docs/scout](docs/scout) has the studies that came before the code.

## Licence

The source is GPL-2.0-or-later, like Return to the Roots. The app binary also
has parts of ESP-IDF (Apache-2.0) in it, so as a whole it is under the GPL
version 3 or later.

| Part | Licence |
|---|---|
| Return to the Roots, with libendian, liblobby, libsiedler2, libutil and mygettext | GPL-2.0-or-later, two small parts BSL-1.0 |
| Boost, kaguya | BSL-1.0 |
| Lua | MIT |
| bzip2 | bzip2-1.0.6 |
| stb_vorbis | MIT or public domain |
| tanmatsu-port-kit | MIT, BSD-2-Clause, Unlicense or CC0-1.0, per file |
| The port | GPL-2.0-or-later; some files MIT or CC0-1.0 |
| ESP-IDF, the drivers and the C and C++ libraries | Apache-2.0, MIT, BSD, ISC, and GPL-3.0-or-later with the GCC exception |

[LICENSE](LICENSE) has the details and `LICENSES/` the texts. The repository
follows [REUSE](https://reuse.software); `tools/reuse-check.sh` checks it.

The Settlers belongs to Ubisoft, of which Blue Byte is a part. This port is
not made, endorsed or supported by Ubisoft, Blue Byte or the Return to the
Roots team.

## Credits

- The [Return to the Roots](https://www.rttr.info) team (Settlers Freaks),
  for the engine. This port would not exist without it.
- Blue Byte, for The Settlers II.
- satoren (kaguya), Lua.org, the Boost authors, Julian Seward (bzip2) and Sean
  Barrett (stb_vorbis).
