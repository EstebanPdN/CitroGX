# Native operations for SNES ports

[Find an equivalent](snes-equivalents.md) · [Run Night train](../../examples/snes/main.cpp) · [Record commands](quads.md)

A port can keep its simulation in ARM code and supply CitroGX with planar
characters, scanline tables and projected edges. The helpers prepare textures
and vertex ranges. `QuadList` writes the PICA200 register lists. The application
owns the GX queue, LCD buffers and completion fence.

All nine headers are optional. Include [citrogx/snes.hpp](../../include/citrogx/snes.hpp)
or just the headers you use. Link the existing CMake target `CitroGX::CitroGX`.
The code requires C++20. It does not start a second renderer, allocate an
emulated machine or load a game.

## Choose the input

| What the port has | Where to start | Output |
| --- | --- | --- |
| Translated routines, clock rates and audio latches | [native.hpp](../../include/citrogx/snes/native.hpp) | Bound native calls, flags, time and four port values |
| VRAM, OAM, CGRAM or an A-to-B transfer | [video.hpp](../../include/citrogx/snes/video.hpp) | Updated bytes and dirty bits |
| Indexed bitmaps, sprites, meters and text | [bitmap.hpp](../../include/citrogx/snes/bitmap.hpp) | Clipped pixels or plane pairs |
| Characters, map cells and sprite attributes | [tiles.hpp](../../include/citrogx/snes/tiles.hpp) | Morton tiles and atlas coordinates |
| Scroll tables and priorities | [layers.hpp](../../include/citrogx/snes/layers.hpp) | Ordered texture rectangles |
| Water, tunnels, rotation and wipes | [effects.hpp](../../include/citrogx/snes/effects.hpp) | Per-row offsets or window intervals |
| Camera-space points and signed words | [math.hpp](../../include/citrogx/snes/math.hpp) | Projected and clipped coordinates |
| Polygon edges and line endpoints | [spans.hpp](../../include/citrogx/snes/spans.hpp) | Four vertices per accepted band |
| Two-color spans | [material.hpp](../../include/citrogx/snes/material.hpp) | A palette, checker mask and vertex paint |

## Follow one picture

### 1. Finish the source step

Resolve immutable control flow during the port build. For a small set of
entry points, construct `LinkedSites` at compile time from a sorted array of
`Entry<State>` values. Group addresses by image and register widths. The
caller supplies **compiled functions**. A missing cursor returns false.
Stop and report that address. A port with a generated block directory can
keep its own index. The library has no opcode fallback.

Use `Clock<From, To>` to carry the fractional remainder between updates.
For example, 60 calls to `Clock<60,32000>::advance(1)` yield 32,000 samples
in total. Keep a separate clock per timeline. The game owns its input queue
and its audio driver. Mark `AudioPorts::pending` when a worker starts. At
the next dependent read, upload or save, call `synchronize` with a function
that waits and fills the four output bytes. A failure leaves the old values
and the pending state intact.

### 2. Update only changed pixels

Bind `VideoMemory` to existing arrays. A `VramPort` consumes bytes in source
order. Its cursor counts words. A low or high write updates the corresponding
byte and advances at the selected phase. A `ColorPort` preserves the phase of
palette writes that cross a job boundary. Keep all these cursors in the
application's saved state.

Use the changed blocks and color banks to invalidate dependent atlas cells.
Two 2 bpp tiles share one 32-byte dirty block. An 8 bpp tile spans two.
Clear a dirty bit only after all consumers have refreshed. A change to one
palette entry can invalidate several tiles. A scroll by itself does not
invalidate the pixels.

Allocate tiled textures in GPU-readable memory. A character in an atlas
starts at `native::texelIndex(x, y, atlasWidth)` for x and y divisible by
eight. Pass a span of at least 64 texels starting there to `tileRGBA8`.
When many tiles share a palette, call `paletteRGBA8` once and use
`tileFromPalette` for each character. A local zero index normally reveals
the lower layer. Pass an opaque zero for a backdrop.

### 3. Draw the layers

The [example](../../examples/snes/main.cpp) uses a 512 × 256 texture for a
400 × 240 landscape. The lower rows use different horizontal offsets for
the reflected sky. The two eyes sample different columns of the same texture.
For each row the sampler uses the layer-local X and Y plus the row's scroll.
An optional column table adds a Y displacement. All samples wrap at the
texture dimensions.

`scanBands` merges equal offsets and splits at texture wraps. `drawLayer`
checks the required space, reserves one contiguous range and records one
draw. Keep the input tables stable. A high-fragmentation table can exceed
the list's capacity. On failure discard the incomplete picture. A port can
precompute a simpler plan for the next frame.

Choose `worldOrder` when a projected world replaces BG1. Insert OBJ,
window and overlay passes in the order required by the game. A window
interval includes its last column. `windowBands` converts it to a rectangle
with an exclusive end. Its coordinates are logical. A PICA scissor uses
physical target coordinates, so rotate it for an LCD target.

### 4. Join the polygons

The bridge in Night train has six piers. Each waist joins two runs at
exactly the same row boundary. Pass signed 8.8 horizontal edges, including
the last X pixel, and an exclusive bottom row. Count with `spanQuads`, skip
zero and reserve that many quads. Pass **four times** that count as the
vertex span to `writeSpans`. The same rule applies to `lineQuads` and
`writeLine`. A failed write may leave a partial range. Never submit it.

The fitter checks each row center against the intended integer coverage.
A band that cannot meet the condition is divided until it can. A shared
row boundary prevents a gap on supersampled targets. Use a 1:1 projection
for that pass. For a 4:3 presentation, call `crop4x3` on the completed
400 × 240 picture and clear the side margins separately.

Use `SpanPalette` and a repeating 8 × 8 checker for the two-color material.
Use the same mask phase across adjacent strips. Set `replace` when erasing
geometry into an intermediate image. Select source-over when placing that
image over a lower layer. Record independent geometry for each eye if
projection changes coverage. A parallel shift can share vertices.

### 5. Submit and check

Use [the queue and cache contract](quads.md#keep-the-order). The list owns
its index table and vertices. The caller owns textures, targets and command
storage. Wait for GPU completion before reading or overwriting them. A
timeout is not a fence.

From a checkout containing this change and a configured devkitPro toolchain:

```sh
cmake -S . -B build-3ds -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake"
cmake --build build-3ds --target snes_train_3dsx
```

Open `build-3ds/snes_train.3dsx` in Azahar. The lower LCD reports the CPU checks,
submission status and matches out of 96,000 pixels for each eye. Press
**START** to exit. The reference reads the generated source texture, then
computes the row offsets, pier coverage and sprite pixels without consulting
the vertex buffer. It checks the two RGBA8 LCD transfers after the queue
fence. It does not exercise an entire cartridge or measure real console speed.

The host target `snes_contracts` runs the same CPU checks without a display.
The ARM example also tests the GPU. No game files are required.
