# render2d: 2D drawing of RttR without OpenGL

Marks: [M] measured here, [R] read in the source, [G] guessed or modelled. Paths without a prefix are under
`~/Projects/ref-settlers2/s25client/libs/s25main/`. Work folder (prototype and logs):
`<scratch>/work/render2d/` (called `$W`).
Nothing was run on the badge. All milliseconds for the badge come from a model (section 5).

## 1. Recommendation

Take (b): replace `ogl/*.cpp` with own files that blit run-length sprites (8-bit index, typed runs) into one
800x480 RGB565 picture. Do not take (a), a GL shim with converted textures, as the shipped renderer.
Keep a very small `glad/glad.h` of our own (types, constants, about 10 matrix and scissor functions), so that
`world/GameWorldView.cpp` compiles unmodified. Keep the GL host build as the reference picture for tests.

Why, in one table (world sprites of one frame, same trace, model of section 5) [G from M counts]:

| Frame (busy 4-AI game, GF 59000) | A: shim, 16-bit textures | B: 8-bit boxes | C: 8-bit runs |
|---|---|---|---|
| t1, town, 276 visible sprites | 29.2 ms | 21.1 ms | 8.4 ms |
| t2, forest and town, the heaviest area | 43.8 ms | 35.1 ms | 18.2 ms |
| t4, dense forest | 22.8 ms | 22.8 ms | 17.7 ms |
| Border, button bar, text (every frame) | 4.2 ms | 3.7 ms | 2.7 ms |

A is a best case: one exact-size texture per sprite, no atlas. The reason is transparent area: the sprite boxes
hold 5.3 times as many pixels as are drawn [M, 937 view positions].

## 2. Every site that reaches OpenGL

Global state, set once in `VideoDriverWrapper::renewViewport()` (`drivers/VideoDriverWrapper.cpp:277-332`) [R]:
ortho 0..w, h..0 (origin top left); alpha test `> 0`; blend `SRC_ALPHA, ONE_MINUS_SRC_ALPHA` on; texture 2D on;
scissor on, full window; cull face on (a quad with a negative size is not drawn); smooth shading; no depth;
dither off; vertex and texcoord arrays on, colour array off; texture env MODULATE; wrap is GL's default, REPEAT.

| Site | What it needs |
|---|---|
| `ogl/glSmartBitmap.cpp:197-241` `generateTexture` | NEAREST; `glTexImage2D` RGBA from BGRA; only with shared textures off |
| `ogl/glSmartBitmap.cpp:268-337` `drawRect` | colour array on, 4 x GLubyte, 1 or 2 QUADS: normal half times `color`, then player half times `player_color`; blend, alpha test |
| `ogl/glTexturePacker.cpp:33-189` | atlas; `GL_PROXY_TEXTURE_2D`, `glGetTexLevelParameteriv`; one BGRA buffer of the atlas size |
| `ogl/glArchivItem_BitmapBase.cpp:72-97` | filter names are swapped: `interpolateTexture_ == true` gives NEAREST, `false` gives LINEAR |
| `ogl/glArchivItem_Bitmap.cpp:20-64` `draw` | `glColor4ub`, 1 QUAD, any scale; source may pass the texture edge, so REPEAT wrap |
| `ogl/glArchivItem_Bitmap_Player.cpp:50-116` | as glSmartBitmap: 2 quads, second half at u + 0.5 |
| `ogl/glArchivItem_Bitmap_Direct.cpp:25-41` `endUpdate` | `glTexSubImage2D` of one rectangle (minimap only) |
| `ogl/glFont.cpp:172-256` | `glColor4ub` tint, n QUADS per string, never scaled by itself |
| `ogl/OpenGLRenderer.cpp:17-67` `draw3DBorder` | 2 `drawPart` strips (2 px), then black untextured TRIANGLE_STRIP, two sides with bevel |
| `ogl/OpenGLRenderer.cpp:69-92` `draw3DContent` | if `illuminated`: COMBINE with RGB_SCALE 2 (modulate2x, clamped), then back to MODULATE |
| `ogl/OpenGLRenderer.cpp:94-108` `drawRect` | untextured QUAD, alpha blend |
| `ogl/OpenGLRenderer.cpp:110-122` `drawLine` | untextured line, width 1 or 2, times the GUI scale; statistics windows only |
| `world/GameWorldView.cpp:142-172,247-255` | `glScissor`; projection push, scale (zoom), translate; modelview push, translate |
| `TerrainRenderer.cpp:785-880, 991-1045` | terrain, edges, roads: float colour array, modulate2x, blend off for terrain, VBO. Not my area |
| `WindowManager.cpp:563-570` `takeScreenshot` | `glReadPixels` BGRA, whole window |
| `desktops/dskTextureTest.cpp:80-127` | 2 textured triangles. Debug desktop: leave out |
| `drivers/VideoDriverWrapper.cpp:182-252` | gen, bind, delete, clear |
| `ogl/VBO.h`, `ogl/BufferHandle.h`; `ogl/DummyRenderer.cpp`; `OpenGLRenderer.cpp:12` | buffers for TerrainRenderer; mock functions; `glFinish` in the benchmark |

Controls, windows, minimaps and game objects do not call GL. They use `ITexture`/`glArchivItem_Bitmap` draw
functions, `glFont::draw` and `IRenderer` (`Window.cpp:401-438`) [R: grep over `libs/s25main`, `libs/s25client`].

Details that a replacement must keep:
- **Clip.** Only `GameWorldView::draw` sets a scissor: full view, or the small `iwObservate` window
  (`ingameWindows/iwObservate.cpp:36,193`) [R].
- **800x480 clamp.** `VideoDriverWrapper::getWindowSize()` returns at least 800x600 (`:478-485`, constant in the
  header at `:116`), and `WindowManager.cpp:416-417` raises the desktop to 800x600. Both must allow 480 lines [R].
  With both changed the game ran at 800x480 on the PC, borders and button bar in place [M].
- **Wrap.** The wrap period is the texture size rounded up to a power of two, and pixels past the bitmap are
  transparent. 48 draws in a frame with windows open, 19 in a menu, wrap [M].
- **Tooltips and the pause picture** are `drawRect` with alpha (`WindowManager.cpp:614` 0x9F000000,
  `dskGameInterface.cpp:1007` whole screen 0x40000000) [R].

## 3. How a sprite is composed

`glSmartBitmap::drawTo` (`ogl/glSmartBitmap.cpp:112-195`) [R]:
1. Items are added in order: body, overlay (ware, clothes), shadow (`Loader.cpp:580-1024`). A later item
   overwrites an earlier one, player pixels included.
2. Normal pixel: palette colour of the item's own palette, alpha 255.
3. Player pixel: index 0..3 in `tex_pdata`. It becomes a grey of palette `colors` 128..131, that is
   ffffff, e8e8e8, b8b8b8, 9c9c9c [M], and the player colour is multiplied in. So a player colour is 4 RGB565
   values. The grey is also written in the normal half, so without a player colour the sprite shows grey.
4. Shadow pixel: black, alpha 0x40, only where nothing else is drawn. Result = destination x 191/255.

**Drawing the layers one after another, shadow FIRST, gives the same picture as the composition.**
Tested over all 6,696 non-empty sprites of a Roman game, 18,226 layers, 3,503,617 pixels: 0 different pixels [M]
(`layerTest()` in `$W/src/rd2.cpp`, log `$W/out/items2/log.txt`). So no composed copy is needed, and
`glTexturePacker` goes away. Every layer of these sprites used the colours of `pal5` [M]: one 256-entry table.

Shadows that are not in a smart bitmap (wares, signs, building sites) are drawn as a plain bitmap with
`COLOR_SHADOW` 0x40000000: the same shadow run, whole sprite.

## 4. What a frame draws

Method: private copies of `OpenGLRenderer.cpp`, `VideoDriverWrapper.cpp`, `WindowManager.cpp` plus `rd2.cpp`,
which hooks glad's pointers, keeps CPU copies of the textures and draws every 2D quad itself. Check against
`glReadPixels`: 16 of 384,000 pixels differ by more than 3 at zoom 1, 0 in menus [M]. So the counts are right.
Game: `ai-battle -m OMAP14.WLD --ai aijh` x4, seeds 1/1, 60,000 GF, played back as a replay at 800x480 from GF
59,000. Tour over the whole map, step 8 nodes, fog off, 937 frames (`$W/out/tour/tour.csv`, `$W/stat.py`) [M]:

| World sprites per frame | median | 90% | max |
|---|---|---|---|
| quads (with the second player quad) | 189 | 469 | 630 |
| quads not fully outside the view | 110 | 301 | 401 |
| pixels in the boxes | 107,639 | 922,177 | 1,991,189 |
| opaque pixels drawn | 27,633 | 111,809 | 213,534 |
| blended pixels (shadow, smoke) | 6,518 | 30,033 | 77,230 |
| runs of opaque or shadow pixels | 5,185 | 18,935 | 43,518 |
| drawn / screen size | 0.09 | 0.37 | 0.76 |

- 39% of the world quads lie outside the view: `GameWorldView` draws extra rows. Cull before any work [M].
- Terrain underneath: up to 900 triangles, up to 464 edge triangles, up to 210 road quads [M].
- Fixed cost each frame: border, figures, button bar 18 bitmaps with 48,468 opaque pixels; text 50 to 70 glyphs [M].
- Names, productivity and building spots on: 45 strings, 307 glyphs, 67 icons more [M].
- Three or four windows open: 341 bitmap quads, 429,831 opaque pixels (1.1 screens), 30 3D borders, 48 wraps [M].
- Menu: 53 bitmaps, 497,722 opaque pixels, 287 glyphs; the background is a 1920x1080 picture scaled by 0.42 [M].

Scaled, tinted, blended [M]:
- Zoom 1.0: **no** world sprite is scaled. In the interface 4 icons (button bar, stretched by 1 pixel, because
  `ctrlImageButton.cpp:13-38` fits the icon to the button) and 28 with windows open; the minimap (LINEAR).
- Any other zoom: every world sprite and shadow is scaled. Factors 0.5 to 3 (`gameData/GuiConsts.h:9`).
- Tint on the normal layer: never seen on a smart bitmap in these runs. It exists for fog of war:
  `FOW_DRAW_COLOR` 0xFF808080 (`FOWObjects.h:15`) [R]. Interface: disabled 0xFFBBBBBB and 0xFF555555.
- Alpha: 0x40000000 shadows (about 40 to 130 a frame), smoke 0x99EEEEEE (1 to 4), fading grain fields (0 to 2, `nodeObjs/noGrainfield.cpp:69`), chat text that fades (`Messenger.cpp:46-50`).
- modulate2x: none in these frames; only `illuminated` buttons.

## 5. Cost model and formats compared

`$W/src/replay.cpp` replays a traced frame (`$W/out/t1`, `t2`, `t4`) through a model of the 256 KB L2 (8 ways,
64-byte lines, picture written once before) and counts instructions per pixel from the disassembly of
`$W/src/kern.c`, built with the badge compiler at -O2: 5 to 6 for a transparent or opaque 16-bit pixel, 7 to 9
for an 8-bit box pixel, about 6 for a pixel in a run plus about 20 per run. Time = instructions x 1.2 + line
fills x 230 cycles, 360 MHz. The 1.2 is a guess (siblings measured about 1.5 cycles per instruction in their
rasterisers), so read the numbers as a ranking and expect up to 1.3 times more.

| t1 / t2 / t4, world | A | B | C |
|---|---|---|---|
| line fills | 26,420 / 35,592 / 14,254 | 15,725 / 22,009 / 11,445 | 7,505 / 12,436 / 10,673 |
| instructions, millions | 3.7 / 6.3 / 4.1 | 3.3 / 6.3 / 4.6 | 1.1 / 3.1 / 3.3 |
| sprite bytes of the frame | 2.37 / 1.31 / 0.33 MB | 1.19 / 0.66 / 0.17 MB | 185 / 174 / 114 KB |

C over the tour, fitted: median 2.2 ms, 90% 8.8 ms, worst 18 ms a frame [G].
With the picture drawn in bands in internal RAM, C drops to 4.7 / 11.4 / 11.4 ms [G]: 77 to 92% of its line
fills are the picture, not the sprites.

The kernel is correct: `rle_blit` against a 32-bit reference over the three traces, largest channel error 1 step
of RGB565, apart from the smoke sprite, which the prototype leaves out (181 and 37 pixels) [M].

**(a) GL shim behind glad/glad.h.** For: about 40 functions, engine code unchanged, `rd2.cpp` shows it works.
Against:
- 1.3 to 3.5 times the line fills of C, and two passes over the box for each player sprite.
- Upload builds 32-bit buffers first. The atlas asked for 4096x4096 (64 MB) [M].
- `glFont` makes 32-bit buffers of 1707x1874, 2172x2342 and 2482x2810 pixels, two each [M]: 55.8 MB at the peak
  for the large font. It must be replaced in any case.
- Smart bitmaps alone: 6,066,497 pixels for one nation [M]: 6.1 MB at 8 bits, 12.1 MB at 16 bits, on top of the
  sources.

**(b) own ogl files.** Reads the source items, no second copy, no upload, no temporary 32-bit buffers.

**RGB565 or 8-bit picture:** RGB565. Only about 160 colours occur in the sprites of a frame [M], so 8 bits would
work for sprites, but terrain light, shadows, smoke, 4 shades for each player colour and text tints would all
need tables, and the PPA needs 7.8 to 8.7 ms to turn an 800x480 L8 picture into RGB565 (port-game
`display.md:333`, Descent on the badge) [R]. That is more than the 8-bit picture saves here.

## 6. Memory found on the way (tell the memory and assets agents)

Items loaded in a Roman game [M, `$W/out/items/log.txt`]:

| Kind | Count | Bytes now | As runs |
|---|---|---|---|
| player bitmaps (2 bytes per pixel, untrimmed) | 6,267 | 14,151,060 | 1,609,470 |
| RLE bitmaps | 1,304 | 7,591,904 | 1,589,411 |
| shadows | 463 | 548,733 | 172,197 |
| raw bitmaps (most are menu and loading pictures) | 99 | 15,778,264 | not packed |
| **palette copies, 824 bytes each (64-bit host)** | 8,131 | 6.7 MB | 1 shared table |
| **fonts: 72,234 glyphs, 11.8 MB file** | 3 fonts | 20.8 MB + 59.5 MB of palette copies | Latin only: about 40 KB |

- **Fonts cannot load as they are.** `assets/base/fonts.lst` holds about 24,079 glyphs per size; only 171 to 174
  of them are below U+0250. Make a Latin (and, if wanted, Cyrillic) `fonts.lst` on the PC for the card, or skip
  the others in an own `ArchivItem_Font.cpp`. `glFont.cpp:95-101` accepts '?' when U+FFFD is missing [R].
- `resource`: 32 bitmaps of 5.9 MB for border sizes the badge never uses; 0.48 MB as runs.
- `menu`: 1920x1080 in BGRA, 8.3 MB. Ship an 800x480 picture instead.
- The global `Loader` is 1,756,520 of the 1,789,752 bytes of bss. `sizeof(glSmartBitmap)` is 108 on the badge,
  so about 16,000 of them [M: compiled with `xsize.sh`]. At 16 bytes each this becomes about 260 KB.
  64 of the 108 bytes are `texCoords`.

## 7. Design of the replacement

Every `#include "ogl/..."` in a file of `libs/s25main/` finds upstream's header first (quotes search the
including file's own folder). An `-I` in front does not help. So make a **copy of `libs/s25main` in the build
folder at configure time and lay our files over it**; then headers can be replaced as well. [R]

### Core: `port/rd2d.h`, `port/rd2d.c` (C, -O2, kernels in internal RAM)
```c
typedef struct { int16_t nx, ny; uint16_t w, h; const uint32_t *rows; const uint8_t *ops; } rd_sprite; // trimmed
// row: { skip, type<<6 | n (1..63), data }, 0,0 ends the row.  type 0 index, 1 player shade 0..3 (data), 2 shadow (no data)
typedef struct { uint16_t *px; int stride; int cx0, cy0, cx1, cy1; int ox, oy; float zoom; } rd_target;
void rd_sprite_draw(const rd_target*, const rd_sprite*, int x, int y, int row0, int row1,
                    const uint16_t pal[256], const uint16_t shade[4]);        // zoom 1, the hot path
void rd_sprite_shadow(...);     // whole sprite as 0x40 black: COLOR_SHADOW
void rd_sprite_alpha(..., uint32_t rgba);   // smoke, grain fade: few pixels
void rd_scaled(..., rd_rect dst, rd_rect src); // decode a row into a line buffer, then nearest; also wrap
void rd_fill(...), rd_line(...), rd_border3d(...);
```
- Shadow on RGB565: `d - ((d >> 2) & 0x39E7)`.
- Tint, modulate2x: make a tinted 256-entry table (palette, colour, factor) and keep 8 of them (4 KB). The hot
  loop then never multiplies. Fog of war is one such table. Player colours: 4 values, kept per colour.
- `rows` gives a direct start for the top clip and for `drawPercent` (building sites). Left and right clip:
  the second loop in `kern.c`.

### Files
| Upstream file | Replace with |
|---|---|
| `ogl/glSmartBitmap.{h,cpp}`, `ogl/glBitmapItem.{h,cpp}` | 16-byte object: first layer, count, origin, size, hasPlayer; layers in one pool, shadows first. `draw`, `drawRect`, `drawPercent`, `drawForPlayer`, `add*`, `getOrigin`, `getSize`, `isPlayer`. No `drawTo`, no texture |
| `ogl/glTexturePacker.{h,cpp}`, `glTexturePackerNode.*` | `add()` and `pack()` do nothing |
| `ogl/glArchivItem_BitmapBase.{h,cpp}` | holds `rd_sprite*`; `deleteTexture()` = drop the runs (the engine calls it after edits); `getTexture()` = non-zero id; `getTexSize()` = `getSize()` |
| `ogl/glArchivItem_Bitmap.cpp`, `_Player.cpp` | `draw()`: zoom 1 and equal sizes go to `rd_sprite_draw`; else `rd_scaled` |
| `ogl/glArchivItem_Bitmap_Direct.cpp` | `endUpdate()` = nothing; `updatePixel()` = `setPixel()`. The minimap is read from its own pixels |
| `ogl/glFont.cpp` | keep all layout code; `drawChar` blits a glyph; glyphs as `rd_sprite` with player runs, `shade` = 4 tints of the text colour, outline = type 0; no atlas |
| `ogl/OpenGLRenderer.cpp` | `SoftRenderer`: `drawRect`, `drawLine`, `draw3DBorder` (black 2-pixel sides with the bevel of `:39-65`), `draw3DContent` (factor 2 table) |
| `ogl/DummyRenderer.cpp`, `desktops/dskTextureTest.cpp`, `dskBenchmark.cpp` | leave out |
| `drivers/VideoDriverWrapper.cpp` | own file: no texture list, `getWindowSize()` = 800x480, `clearScreen`, `swapBuffers` = present |
| `WindowManager.cpp` | copy with 2 replacements: the `elMax(minSize, ...)` clamp, the screenshot |
| `world/GameWorldView.cpp` | **unmodified**: our `glad/glad.h` gives `glScissor, glMatrixMode, glPushMatrix, glPopMatrix, glScalef, glTranslatef`, which set clip, origin and zoom of the `rd_target` |

### When runs are made
`print()`, `getPixel()` and `create()` of libsiedler2 are not virtual, so raw pixels must stay for the few items
that others read: map image 561 (`Loader.cpp:962-1011`), terrain sheets (`:1026-1078`),
`customborderbuilder.cpp:226-232`, `ctrlMapSelection.cpp:70-127` [R]. Rule: after an archive is loaded, pack all
player and shadow bitmaps and free their pixels (`getPixelData()`, `tex_pdata` and the palette copy are reachable
from our derived classes); pack the other RLE bitmaps at first draw or at the end of `fillCaches()`.
`removePalette()` throws for a paletted bitmap (`ArchivItem_BitmapBase.cpp:353-358`): own the setter in a
replacement of that file, with one shared palette.

### Second step: bands and the second core
Let the draw functions write a list instead of pixels: about 24 bytes a draw, at most about 700 draws in the
world plus 341 for windows. Core 1 then paints bands of 800x40 (64,000 bytes, internal RAM): terrain, sprites,
copy out. The model gives 18.2 to 11.4 ms for the worst frame, off the game core. Needs: no sprite freed while a
list is in use, and the terrain painter must accept a band. Build the direct path first with `rd_target` as the
only access to the picture, so that bands are a change in one place.

## 8. Order of work and tests

1. `rd2d.c` and the sprite packer on the PC, with the layer test and the kernel test of `$W/src`.
2. Host build of the engine with our `ogl/` files and an SDL window. Compare pictures with the GL build on the
   same replay and GF: error at most 1 step of RGB565 at zoom 1.
3. Latin `fonts.lst`, shared palettes, smaller `glSmartBitmap`.
4. Badge: one heartbeat line with 2D ms, draws, pixels. Then decide on bands.
5. Zoom: allow 1.0 only at first; then 0.5 and 2 through `rd_scaled`.

## 9. Open points

- Cost on the badge is modelled, not measured. Only one map, one landscape and Roman players were counted.
- Fog-of-war tints did not occur in the replay: share unknown. A tint costs only a table.
- Windows open cost about 430,000 opaque pixels more. By the same model that is about 17 ms [G]. Remedy: skip
  world sprites that lie fully under a window, or keep windows in their own picture.
- The minimap and the splash picture use LINEAR; nearest will look rougher.
- A smart bitmap with alpha below 1 (fading grain) drawn layer by layer shows its shadow through the body: a
  small difference from upstream.
