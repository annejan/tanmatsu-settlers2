# Terrain: TerrainRenderer replacement

Marks: [M] measured here, [R] read in source or notes, [G] guessed or calculated from a model. Nothing here ran on the badge.
E/ = ~/Projects/ref-settlers2/s25client/libs/s25main/, W/ = <scratch>/work/terrain/

## Result

Upstream's TerrainRenderer needs 26.6 MB for a 256x256 map. That does not fit in 28 MB of PSRAM. A replacement with the same
public interface is written and runs in the real engine on the PC. It needs 5 bytes a node plus about 1.6 MB fixed.
Its inner code, built with the badge compiler, takes 10.3 to 12.7 instructions a pixel for a full 800x480 view [M].
It keeps the terrain as a scrolling picture, so most frames draw no terrain at all.

Files, ready to move into `port/`:
- W/terr_core.h, W/terr_core.cpp (225 lines): the rasteriser. No heap, no OS calls, no engine types.
- W/eng/inc/TerrainRenderer.h (42 lines), W/eng/TerrainRenderer.cpp (379 lines): the engine class on top of it.
- W/eng/bld.sh, W/eng/run.sh: build and run it in the host engine. W/host.cpp: comparison and map statistics.
- W/sim.cpp: RV32IMF interpreter with a cache model, runs the badge compiler's output.
- Pictures: W/shot_fog_new_over_old.png, W/shot_roads_new_over_old.png, W/shot_wasteland_winter_new_left.png

## 1. Memory of upstream

Sizes with the badge compiler (W/sz/sz.cpp) [M]: Vertex 36, Borders 32, Triangle 24, ColorTriangle 36, MapNode 200 bytes.
`terrain` is 2 bytes a node. The arrays are declared at E/TerrainRenderer.h (`vertices` to `borders`).

The gl_* arrays have 2 triangles a node plus one a border. `init()` sizes them for 2 a node; `generateOpenGL()` then calls
`resize(numTriangles)`. libstdc++ grows by max(size, n) (`_M_check_len`, bits/stl_vector.h:2197-2203), so the capacity becomes
4 triangles a node, 336 bytes. Checked with W/cap.cpp: size 157072, capacity 262144 [M].

| Map | vertices | terrain | borders | gl_* in use | gl_* allocated | total live | peak while loading | new, per-node part |
|---|---|---|---|---|---|---|---|---|
| 64x64 | 147 KB | 8 KB | 131 KB | 0.79 MB | 1.38 MB | 1.66 MB | 1.96 MB | 20 KB |
| 128x128 | 590 KB | 33 KB | 524 KB | 3.30 MB | 5.51 MB | 6.65 MB | 7.83 MB | 82 KB |
| 256x256 | 2.36 MB | 131 KB | 2.10 MB | 13.5 MB | 22.0 MB | 26.6 MB | 31.3 MB | 328 KB |

The table is calculated from the measured sizes (W/mem.py; decimal MB). "In use" takes 0.29, 0.40, 0.45 borders a node.
With `vbo=1` a second copy goes to the GL driver (E/TerrainRenderer.cpp, `vbo_vertices.fill`).

Check on the host [M], heapcount.so, vbo=0, same map, old minus new live heap:
- EUROPE.WLD (224x224): 565151 - 547757 = 17394 KB. Calculated: 20.4 MB old, about 2.8 MB new.
- MISS205.WLD (192x128): 538045 - 530630 = 7415 KB. Calculated: 10.0 MB old, about 2.7 MB new.

`draw()` also builds vectors of vectors for tiles, borders and roads every frame. The new one allocates nothing in steady state,
except a small list of changed nodes.

New, fixed part [calculated from the code]: cached picture 1024x512x2 = 1024 KB, composite cache 192 x 2 KB = 384 KB,
base pictures 4 KB a terrain type (up to 24 types, 96 KB), edge pictures 12 KB an edge type (60 KB), roads 4 KB: all PSRAM.
Light table 32 KB and its 2 KB reciprocal table: internal RAM.

## 2. What upstream draws (facts for the design)

- Triangles are 56 wide and 28 high, 5 pixels a height step (`TR_W`, `TR_H`, `HEIGHT_FACTOR`, gameData/MapConsts.h) [R].
- Textures: rectangles of one 256x256 8-bit picture a landscape, TEX5/6/7.LBM [R: data/RTTR/gamedata/world/*.lua].
  Terrain 32x31 (one 37x31, some 30x30 and 31x33); water and lava 53x54, "rotated"; edges and roads 64x16.
- One landscape a map: `MapLoader::getTerrainFromS2` (E/world/MapLoader.cpp:230-235). So one palette and one light table.
  The replacement throws when a second texture file shows up.
- Transparent index: 0 (LoadLBM.cpp: mask is 0 in all three files [M]). Blending is off for terrain (index 0 is black),
  on for edges and roads. There is no partial alpha: a keyed copy is exact. 49 to 64 % of an edge texture is key [M].
- Filter: nearest (E/ogl/glArchivItem_BitmapBase.cpp:87; the flag's meaning is inverted there, the default gives GL_NEAREST).
- Light: `clr = -s*s/65536 + s/90 + 0.38`, s = 0..128 (`recalcShadow` clamps, E/world/World.cpp), so 0.38 to 1.552.
  The colour is stored halved and doubled by GL_RGB_SCALE (`TEXTURE_COLOR_DIVISOR` 2), then clamped at 255. The divisor has no
  other effect: use the plain factor.
- Fog of war: half the light. Unexplored: 0. Interpolated over the triangle like any other light.
- An edge is a triangle (side A, side B, centre of the neighbour triangle). Its light at the centre is the mean of the three
  corners, so it lies on the same light plane as the triangle below it. The higher `edgePriority` draws over the lower.
- Roads: parallelograms, 64x16 keyed, offsets in `drawWays`' `begin_end_coords`; 4 textures (normal, upgraded, boat, mountain).
- Water: palette F0-F7, 8 frames; lava: F8-FB, 4 frames [M: CRNG chunks]. One frame lasts 196.9 ms (5/16 of 630 ms), 5.08 a second
  (`getGlobalAnimation`, E/network/GameClient.cpp:1566).
- Swamp, ice floes and the water's edge use F0-F7 too but stand still in RttR [M: `W/host <S2> anim`]. A palette cycle alone
  would move them. The replacement gives those texels free palette numbers; there were enough in the four maps that I checked.
- Map wrap: node coordinates modulo the map size; the offset stays in 0..map size, so it jumps at the seam (GameWorldView::moveTo).

Statistics over 49 maps (`W/host <S2> stats`) [M]: 0.08 to 1.0 borders a node, 4 to 34 % of triangles have an edge, highest
altitude 11 to 41, 60 to 541 different edge combinations a map, 0 to 75 in one view (five views).

## 3. The design

Key fact: at zoom 1 a node's neighbours are always 28 or 56 pixels away in x. Height only moves pixels in y. So:

1. At load every terrain type is resampled once to a canonical triangle picture, up and down: one column a screen pixel,
   32 texels a column, stored column by column. Column = x - x0. No u step in the inner loop.
2. Edges are canonical pictures too (edge x up/down x 3 sides). A triangle with edges uses a composite of base + up to 3 edges,
   made on first use, in a 4-way cache of 192. So there is no edge pass, no key test and no overdraw (1.00) [M].
3. Light: 64 levels x 256 colours of RGB565 (32 KB). One level per 4 pixels.
4. Water and lava: rewrite 8 + 4 columns of the light table (768 values) at each frame change. No 8 or 4 copies of the textures.
5. Edge positions use a table 65536/dy and the same formula on both sides of a shared edge: no holes [M: 0 in four views].

Inner loop, per pixel: `srli, add, lbu, slli, add, lhu, sh, add`, and 6 instructions per group of 4.
A flat triangle (left and right corner at the same height) drops the `srli` and the texel step.

Per node: altitude, light (8 bit, 0..1.5523), t1, t2 as map-local numbers, and one byte with 3 x 2 bits of road type.

## 4. Cost

Badge compiler, -O2, run in W/sim.cpp; pixels are bit-identical to the host build (one view: 8 of 384000 differ) [M].
Full 800x480 view, composites already made:

| View | instr./pixel | all | PSRAM lines read (64 B) | of these the picture |
|---|---|---|---|---|
| JAPAN 0,0 (much water) | 10.28 | 3.95 M | 12072 | 12000 |
| MISS205 1000,900 | 11.38 | 4.37 M | 14729 | 12000 |
| OMAP17 -300,-200 (most edges) | 12.14 | 4.66 M | 12772 | 12000 |
| EUROPE 4000,2500 | 12.67 | 4.86 M | 15880 | 12000 |

About 550 triangles and 15000 rows a view, 1100 float divisions. First view with an empty composite cache: EUROPE 21 against
14.1 ms (optimistic model). -Os costs 5 % more (13.32), -O3 gains 1 %.
Small areas stay cheap: 800x8 13.6, 64x32 16.1, 128x64 14.3, a 16x480 strip 23.5 instructions a pixel.

Time at 360 MHz [G, from the counts]. 1.5 cycles an instruction is what ponycamp-demo-2027 measured for its rasteriser on the
badge (its NOTES.md, src/meter.c). 230 cycles a PSRAM miss is the brief's number.

| Full 800x480 redraw | One core | Two cores (top and bottom half) |
|---|---|---|
| Instructions | 16 to 20 ms | 8 to 10 ms |
| PSRAM misses, drawing straight into PSRAM | 8 to 10 ms | 8 to 10 ms (shared bus, does not split) |
| Sum | 24 to 30 ms | 16 to 20 ms |

Three quarters or more of the misses are the picture itself. Drawing in internal bands of 800x32 and sending them by DMA removes
them from the CPU: about 17 to 22 ms on one core, 9 to 11 on two [G].

## 5. The cached picture

1024x512 RGB565, a torus in map pixels, in blocks of 64x32. Each block has its place, a dirty flag, an "animated" flag and the
animation frame. `draw()` redraws a block when its place is new (scroll), a node near it changed, or it is animated and the frame
moved on. Neighbouring blocks in a row are drawn as one run. Then the view is copied to the frame.

What marks blocks:
- `altitudeChanged`, `visibilityChanged`: called by GameWorldViewer (E/world/GameWorldViewer.cpp:57-76, visibilityChanged()).
  More than 200 changes in a frame: redraw all.
- Roads have no callback. `draw()` compares the 3 roads of each node in view with the stored byte, as upstream reads them each frame.
- `updateAllColors`: all.
The seam: the offset is moved by whole map sizes to the copy nearest the last one, so crossing it does not empty the cache.

Correctness test [M]: `TERR_CHECK=1` draws each frame a second time without the cache and compares. MAP10.WLD (64x64), 6 long
drags over several seams, then 18 s of a fast AI game with fog and new roads: 3789 of 3800 frames equal within 2 of 31 steps;
the other 11 had 1 to 23 pixels off. Cause (not proven): the light groups of 4 start at the clip edge.

Cost with the cache [G]:
- Still view, no water: only the copy. The CPU's own copy of 768 KB is about 9.7 ms (scaled from 7.3 ms for 576 KB, tanmatsu-ink,
  symptoms/6-slow.md:84). By DMA it is about 6 ms in the background (scaled from System Shock's 3.0 ms, display.md).
- Scroll by 8 pixels in x and y: about 5 blocks, 0.5 ms.
- Water: a view full of water is redrawn 5 times a second, about 25 ms each on one core. Spread the animated blocks over the
  6 or so frames of a step (for example 40 blocks a frame): about 5 ms a frame at worst. Not in the prototype.
- Big fog change or a jump: one full redraw.
Against that, a full redraw each frame costs 16 to 30 ms. Recommendation: use the cache.

DMA copy: `esp_async_fbcpy` (esp_lcd/priv_include/esp_async_fbcpy.h, IDF v6.0.2) copies a rectangle between pictures through the
2D-DMA. The header is private; the PPA at scale 1 is the public way. The torus gives up to 4 rectangles. Before the copy, write
back the CPU's lines of the drawn blocks; after it, invalidate the frame. Not tested.

## 6. How it looks

In the real engine, old and new side by side: greenland, wasteland, winter, fog edges, roads. I see no difference in the pictures.
Against a float reference with nearest sampling: PSNR 22 to 37 dB. The differences are single texels that nearest sampling picks one
row off; 64 rows a column gives 3 dB more, costs double the texture memory, and I could not see it. Use 32 (`TERR_VSH` 5).

## 7. How to put it in the port

- Leave out upstream's `TerrainRenderer.cpp`. Compile ours, `terr_core.cpp` with -O2, the rest with -Os.
- `TerrainRenderer.h`: put ours in a folder that comes before `libs/s25main` in the include path. It works because the only
  includer outside TerrainRenderer.cpp is E/world/GameWorldViewer.h:8, and `world/` has no file of that name. 23 host objects see
  the header; all built and linked unchanged [M].
- Size on the badge compiler [M]: 17864 + 5100 = 23 KB, upstream's object 34.7 KB.
- `draw()` needs four things from the GL shim, in place of the glGet calls in the prototype: the current translation as two integers,
  the scissor rectangle, the target picture and its stride. GameWorldView.cpp:146-172 sets the first two and can stay unmodified.
  Delete the block "Host only" at the end of `draw()`.
- Light table: `heap_caps_malloc(32 KB, MALLOC_CAP_INTERNAL)` at map load; `terr_recip` in internal .bss. In the prototype both are
  plain vectors.
- `GY` is 32 in the prototype for the 600-line test window. Set 16 on the badge.
- Second views (iwObservate) are smaller than half the screen: they are drawn directly, without the cache.
- Zoom: the core only does zoom 1. Force it: dskGameInterface.cpp:942-976 and `setZoomFactor`. At any other zoom the drawn terrain
  would not match the sprites.
- Two cores: `terr::draw` writes the composite cache, `tick` and the counters in `Ctx`. Give each core its own `Ctx` and composite cache.

Found on the way: `VideoDriverWrapper::MinWindowSize` is 800x600 (E/drivers/VideoDriverWrapper.h:116) and clamps in Settings.cpp:99,
VideoDriverWrapper.cpp:482-483 and WindowManager.cpp:416. On an 800x480 screen the unmodified engine draws the bottom 120 lines of
the world black [M, W/shot_fog_new_over_old.png]. The port must set it to 800x480.

## 8. Not done, and limits of these numbers

- No badge run. Cycle counts are a model; the interpreter counts instructions exactly but its caches are my assumption
  (L1 64 KB 2-way, L2 256 KB 8-way, 64-byte lines; tanmatsu-homm2 runs L2 with 128-byte lines).
- Boat roads, upgraded roads, mountain roads, lava and catapult-time altitude changes were not seen on the screen.
- Steep overlaps draw in node order; upstream draws by terrain type. I saw no case where it shows.
- The water share for the sound counts the same nodes as upstream; not compared number by number.
- My engine runs until about 02:07 used X display :77, which belongs to another agent's Xvfb (mine had failed to start). They put a game
  window there and sent mouse clicks and moves to it. Later runs used :191. If an agent on :77 has odd screenshots from about
  02:02 to 02:07, that is why.
