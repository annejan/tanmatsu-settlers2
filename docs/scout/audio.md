# Audio: report for the Settlers II (RttR) port to the Tanmatsu badge

Paths: `X` = ~/Projects/ref-settlers2/s25client, `W` = <scratch>/work/audio.
Marks: [M] measured, [R] read in the source, [G] guessed. Nothing here ran on the badge.

## 1. Conclusion

1. Music: play the 14 Ogg files that RttR ships (`X/data/RTTR/MUSIC/SNG/SNG_0001..0014.OGG`), streamed from the card
   by stb_vorbis in a task on core 1. No conversion by the user is needed.
2. The CD tracks are 7 of the same 14 tunes in another arrangement, plus one other piece. Offer them as an optional
   second playlist. The same code plays them. The XMIDI files are not used.
3. Replace two upstream sources (`LoadSND.cpp`, `convertSounds.cpp`), leave out libsamplerate, add one driver class,
   and attach it with one `-Wl,--wrap`. No upstream file needs a text patch for sound.
4. A draft of all this exists in `W/draft/`. Its core passes a host test with ASan and UBSan [M]. The badge branch
   (`#ifdef ESP_PLATFORM`: tasks, tpk_audio) is neither compiled nor run. The host test is single-threaded, so the
   locking between the three threads is not tested either.

## 2. The driver contract [R]

- `X/libs/driver/include/driver/AudioInterface.h`: abstract `driver::IAudioDriver`.
- `X/libs/driver/src/AudioDriver.cpp` + `AudioDriver.h`: base class. It keeps the handles and the map from
  `EffectPlayId` to channel. `playEffect`, `stopEffect`, `unloadSound`, `registerForUnload`, `isInitialized` are
  `final` there. Use it unchanged.
- `X/libs/s25main/drivers/AudioDriverWrapper.cpp`: the singleton AUDIODRIVER. Use it unchanged.
  - `loadEffect(ArchivItem_Sound)` and `loadMusic(ArchivItem_Sound)` (:128-156) write the item into a memory vector and
    give the driver `(data, ".wav" / ".ogg")`. The overloads with a path have no caller in the engine that I found.
  - `loadDriver(std::string&)` (:93) uses boost::dll. `loadDriver(std::unique_ptr<IAudioDriver>)` (:87) takes an object.
- `SoundItem.h:21`: a sound goes to the driver at its first play, and its handle stays with the item after that.
- The callback `msgMusicFinished()` runs `MusicPlayer::playNext()` directly (AudioDriverWrapper.cpp:176, MusicPlayer.h).
  The SDL driver calls it from the mixer's thread. Do not copy that: `playNext` changes the playlist, writes the log and
  loads files. On the badge the game thread must make this call.
- An effect has a volume of 0-255 and no position: no panning is needed.

Volumes in SDL: effect = master * volume / 255 / 2 of 128 (AudioSDL.cpp:258), music = volume / 2 of 128 (:255).
The draft keeps this law (x / 256).

## 3. Effects

`DATA/SOUNDDAT/SOUND.LST` is 349,788 bytes with 200 slots [M, `tools/audio_lst.py`]:

| What | Value |
| --- | --- |
| Slot 0 | XMIDI (`FORM..XDIR`), 23,440 bytes; RttR loads it, I found no code that plays it |
| Effects | 55 raw items without a header, unsigned 8 bit mono; 54 are in `sound.scs`, slot 108 is 2 bytes of silence |
| Rates (from sound.scs) | 11025 Hz for most; 6000 (78, 94), 6500 (104), 9000 (82, 107, 110), 10025 (105) |
| Length | 0.04 to 1.80 s; the longest are 98-100, the sea, 19,849 bytes |
| Samples in total | 325,612 bytes as shipped |

What upstream does at start (`Loader.cpp:271-285`, `convertSounds.cpp`): resamples all to 44100 Hz with libsamplerate's
SincFastest.

- Result: 1,380,124 bytes instead of 325,612 [M, `W/conv`].
- Cost: 134 ms on this PC, 1.36 G x86 instructions, 96% of them in `sinc_mono_vari_process` [M, callgrind].
  That function calculates in `double`, which the P4 does in software: tens of seconds at each start [G].
- Code: `src_sinc.c` with its three tables is 1,473,575 bytes at -Os [M, `riscv32-esp-elf-size`].
  **`trial.elf` does not contain it**: `src_new`, `src_process`, `src_reset`, `src_delete`, `src_strerror` are
  undefined there [M, nm]. The 2,722,298 bytes of the trial link are thus without it, and with it no image would fit.

Replacement `convertSounds.cpp` (`W/draft/convertSounds.cpp`, 25 lines): writes only the rate from `sound.scs` into the
WAV header. The mixer resamples while it plays, with linear interpolation. 0.6 ms on the host with ASan [M].

Memory after that: 350 KB in the archive, plus at most 326 KB of driver copies when every effect has been heard.

### How many at once

- [R] `SoundManager` allows 3 of each sound id (`SoundManager.h:64`, `SoundManager.cpp:46,87`), one looped sea sound
  (98-100) and bird sounds. The interface sounds 110-114 have no limit. There is no limit over all ids.
- [R] SDL has 64 channels (`AudioDriver.h:33`). When none is free the driver returns -1, the engine gets
  `EffectPlayId::Invalid`, and the sound is skipped without harm.
- [G] 16 voices are enough: nearly all sounds are shorter than 1.8 s. Not measured in a real game (the host build has no
  audio driver). Log the highest number of voices in the heartbeat and raise it if it reaches 16.
- [R] `isEffectPlaying` is called for each picture (sea, dskGameInterface.cpp:1011), so it must not wait for the mixer:
  the draft reads an atomic flag.

## 4. Music in RttR

- [R] `Loader::loadSounds` (Loader.cpp:288-313) lists `<RTTR_RTTR>/MUSIC/SNG/*.ogg` (extension in any case, sorted by
  `listDir`) and loads **every file whole** into `sng_lst`. Song `sNN` of a playlist is entry NN-1 of that sorted list, so
  a missing file shifts all later ones. The credits play entry 8 without end (dskCredits.cpp:295).
- [M] That is 14,598,939 bytes of the 28 MB. At the first play `loadMusic` makes the driver's copy as well, and the handle
  keeps it: up to twice as much after all songs were heard [R].
- [R] Playlist `RTTR/MUSIC/S2_Standard.pll`: first line `0 in_order`, then s01 to s14. Another line is a path, used as it
  stands (no `<RTTR_...>` expansion): give absolute paths. User playlists: `<RTTR_USERDATA>/playlists/*.pll`.
- [R] **Music is off by default**: `Settings.cpp:129-132` has musicEnabled=false, music volume 30, effects 75 (of 255).
- [R] `data/RTTR/MUSIC/SNG/*` is marked CC0-1.0, copyright Settlers Freaks (`.reuse/dep5`). The tunes are the game's own,
  so do not lean on that line for a redistribution: let the user copy the files from the RttR checkout or release.
- [R] The XMIDI files `DATA/SOUNDDAT/SNG/SNG_*.DAT` are never opened by the engine. They need not be on the card.

| Files | Format [M, ffprobe] | Size | Length |
| --- | --- | --- | --- |
| SNG_0001..0014.OGG | Vorbis, 44100 Hz, stereo, 80 kbit/s nominal | 0.48 to 2.02 MB, 14.6 MB in all | 60 to 248 s |

## 5. The CD tracks in SETTLERS2.gog

`SETTLERS2.ins` is a cue sheet. The image is 292,426,512 bytes = 124,331 sectors of 2352 bytes. A time mm:ss:ff is sector
(mm*60+ss)*75+ff from the start of the file. An audio sector is 2352 bytes of plain PCM: signed 16 bit, little endian,
stereo, 44100 Hz. Byte order checked: the mean step between samples is 0.08-0.27 of the mean level as little endian and
1.3 as big endian (noise) [M].

Script: `<scratch>/tools/gogcd.py IMAGE.ins OUTDIR [track ...]` writes WAV files.
All 8 tracks were extracted; ffprobe on each says `pcm_s16le,44100,2` and the length of the table [M].
Every track starts with 3.03 to 3.06 s of silence and ends with about 2 s: cut 2.9 s at the front.

| Track | Sectors | Length | Same tune as (chroma match over 20 s; no other pair is above 0.71) |
| --- | --- | --- | --- |
| 1 | 0-170 | 2.28 s | data |
| 2 | 171-11862 | 155.89 s | none (best 0.70) |
| 3 | 11863-25290 | 179.04 s | s01 (0.94) |
| 4 | 25291-38379 | 174.52 s | s04 (0.98) |
| 5 | 38380-51407 | 173.71 s | s06 (0.86) |
| 6 | 51408-68224 | 224.23 s | s03 (0.95) |
| 7 | 68225-101464 | 443.20 s | s07 (0.94) |
| 8 | 101465-111131 | 128.89 s | s02 (0.89) |
| 9 | 111132-124330 | 175.99 s | s14 (0.96) |

The match is by calculation (`W/match.py`); nobody listened.

To Ogg: `ffmpeg -ss 2.9 -i track02.wav -c:a libvorbis -q:a 3 s2cd_02.ogg`. All 8 take 8 s on this PC and 22.8 MB together
(1.95 to 6.05 MB each, about 109 kbit/s) [M]. The results are in `W/cd/`.
The CD is about 4 dB louder than the RttR files (mean -18.2 against -22.8 dB) [M, one track each].

## 6. Which path

| Path | For | Against |
| --- | --- | --- |
| **RttR's Ogg files (chosen)** | complete (14), what the engine expects, ready to copy | rendered from MIDI, quiet |
| CD tracks | another arrangement, the user owns them | 8 pieces, the user must run a script |
| XMIDI with libADLMIDI | 100 KB of data | OPL core, instrument bank and sequencer: more code and CPU; the engine asks for Ogg |

One decoder serves the first two. Keep the CD files **out of** `MUSIC/SNG` (they would become s15 and up): put them in
`MUSIC/CD/` with a playlist `playlists/S2_CD.pll` of absolute paths. The player's own window (iwMusicPlayer) then offers it.

## 7. Cost on the badge

Counted with the badge's compiler and `tanmatsu-dethrace/tools/rv32sim.py` (instructions only, no caches):

| Part | Instructions [M] | Of 360 MHz, one a cycle |
| --- | --- | --- |
| Vorbis, SNG_0007 (first 3 s), -O2 | 12.7 M for a second of music, 3.3 M loads | 3.5% |
| the same, -Os | 15.0 M | 4.2% |
| Opening a track | 21 M | 58 ms and more, plus the card |
| Draft mixer, 4 voices + music | 5.1 M a second | 1.4% |
| Draft mixer, 16 voices + music | 16.2 M a second | 4.5% |

The simulated decoder's output differs from ffmpeg's by at most 1 of 32768 [M].

**A warning from the sibling**: homm2 build 5 logged 240-400 ms of decoding a second on the badge (its NOTES.md:134),
5 to 10 times these counts. That number is wall time and contains card reads and every higher task on core 1, among them
its picture conversion [R for the method, G for the cause]. The decoder's own cost on the badge is therefore open.
Measure it early. If it is really high: decode on whichever core is idle, or re-encode to 22050 Hz.

Size, rv32 -Os/-O2 objects [M]: stb_vorbis 28.1 KB (-Os) or 34.3 KB (-O2); driver 5.6 KB; LoadSND 2.7 KB (was 8.7);
convertSounds 4.8 KB (was 7.0 plus 1,473 KB libsamplerate). RttR's MIDI and XMIDI classes take 10.9 KB in trial.elf
and could go later.

PSRAM: ring 256 KB (1.5 s), decoder arena 320 KB (needs 163 to 178 KB in a 64-bit build [M]), effects 0.7 MB.
Internal RAM: music task stack 16 KB, audio task stack 4 KB (`CONFIG_TPK_AUDIO_TASK_STACK`), tpk block 2 KB.

## 8. What to build

### Replace or leave out

| Upstream | Badge |
| --- | --- |
| `external/libsiedler2/src/LoadSND.cpp` | `W/draft/LoadSND.cpp`: for `.ogg` the item holds the **path** as its data. Everything between it and the driver stays upstream's: allocator, glArchivItem_Sound_Other, AudioDriverWrapper. Other types return UNSUPPORTED_FORMAT |
| `libs/s25main/convertSounds.cpp` | `W/draft/convertSounds.cpp` |
| libsamplerate, `extras/audioDrivers/SDL` | not built |
| `AudioDriverWrapper::loadDriver(std::string&)` | wrapped, see below |

`LoadLST.cpp` reads the effects through `loadType`, not `loadSND`, so the replacement does not touch them [R].

```
-Wl,--wrap=_ZN18AudioDriverWrapper10loadDriverERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE

extern "C" bool __wrap__ZN18AudioDriverWrapper10loadDriverERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE(
    AudioDriverWrapper* self, std::string&)
{ return self->loadDriver(std::unique_ptr<driver::IAudioDriver>(new AudioTanmatsu(self))); }
```

The symbol name is from trial.elf [M]. The only caller is GameManager.cpp:61, another object file with an undefined reference to it, so the
wrap applies [M, nm]; the wrap itself is not linked yet. If the video part replaces `DriverWrapper.cpp` anyway, handing out
`CreateAudioInstance` / `FreeAudioInstance` from its `getFunction` is the alternative. The options page lists audio drivers
with `DriverWrapper::loadDriverList` (dskOptions.cpp:422): the replacement should return one entry or none.

### The driver: class AudioTanmatsu : driver::AudioDriver

| Function | Does |
| --- | --- |
| `getName` | a name for the log |
| `initialize` | ring and arena in PSRAM, `setNumChannels(16)`, music task (core 1, priority 3), `tpk_audio_start(s2_audio_fill)` |
| `cleanUp` | stop music, `tpk_audio_stop()`, all voices off, `AudioDriver::cleanUp()` |
| `loadEffect(data, ext)` | checks the 44 byte header, keeps the 8 bit samples and the step |
| `loadEffect(path)` | null handle, not used |
| `loadMusic(data, ext)` | the data is a path: calls the next one |
| `loadMusic(path)` | keeps the path, opens nothing |
| `doPlayEffect` | first free voice or -1; the voice points at the loaded samples, no copy (homm2 copies at each play) |
| `doStopEffect`, `isEffectPlaying`, `changeVolume`, `setMasterEffectVolume`, `setMusicVolume` | as named |
| `playMusic(sound, repeats)` | gives path and repeats to the music task; the newest request wins; the game never waits for the card |
| `stopMusic` | fade-out of 1 s, as upstream; no "finished" call |
| `doUnloadSound` | voices with this sample off under the lock, then free |
| `static poll()` | **game thread, once a picture**: calls `msgMusicFinished()` if a track ended by itself |

Free functions: `s2_audio_fill` (tpk callback: voices as mono sum, music, clamp) and `s2_music_step` (music task: request,
open, decode 1024 frames into the ring). The card is read only in the music task and never under the mixer's lock.
`poll()` belongs in the badge's video driver, in `messageLoop()`: `GameManager::run` calls it for each picture.

Host test (`W/draft/build.sh`) [M]: all 54 effects load and play to their end; of 20 loops 16 play; unloading a playing sample
is silent and safe; SNG_0001 ends after 60.05 s with exactly one finished call; repeat -1 gives none in 70 s; 1.1 s after
stopMusic the output is 0 and there is no finished call.

### Settings

Upstream's defaults give a silent badge: music off, and 30/255 is -18.6 dB on tracks that are already quiet. Ship a
first-start CONFIG.INI (section and keys as in Settings.cpp:285-290: `musik`, `musik_volume`, `effekte`, `effekte_volume`,
`bird_sounds`, `playlist`) or patch the four lines 129-132 by find-and-replace: music on, music 120, effects 160 [G: start
values for the ear]. Codec volume 100 at start: homm2's player heard nothing at 60 (its NOTES.md, build 6).

## 9. On the card

| From | To (under the folder that `<RTTR_RTTR>` / `<RTTR_GAME>` / `<RTTR_USERDATA>` expand to) | Size |
| --- | --- | --- |
| `X/data/RTTR/MUSIC/` (14 OGG + S2_Standard.pll) | `RTTR/MUSIC/` | 14,599,006 bytes |
| `X/data/RTTR/sound.scs` | `RTTR/sound.scs` | small, **needed**: without it no rates |
| the game's `DATA/SOUNDDAT/SOUND.LST` | `S2/DATA/SOUNDDAT/SOUND.LST` | 349,788 bytes, **needed**: the start fails without it |
| optional: `s2cd_02..09.ogg` | `RTTR/MUSIC/CD/` and `playlists/S2_CD.pll` | 22.8 MB |
| not needed | `DATA/SOUNDDAT/SNG/*.DAT`, `SETTLERS2.gog`, `SETTLERS2.ins` | |

If `MUSIC/SNG` is missing the engine only logs a warning and runs without music [R, Loader.cpp:306].

## 10. Open points

- Decode cost, voice count and loudness on the badge.
- A track that cannot be opened ends the playlist (no finished call, to avoid an endless loop through missing files).
- Files that are not 44100 Hz are refused with a log line. Add homm2's doubling if 22050 Hz files become necessary.
- MP3, WAV and MIDI in a user's playlist do not play (upstream: through SDL_mixer).
- When the game thread is blocked (loading, saving), a running track and the effects go on; only the change to the next
  track waits for the next `poll()`.
