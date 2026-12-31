# Command lists

![A row of small blocks. One block is red.](img/open-03.svg)

**The GPU has registers, not functions. A command list is a row of numbers that writes these registers in the correct sequence.**

A register holds one setting: the address of a texture, the width of the target, the source of a combiner stage. The GPU has 768 registers, with numbers from 0x000 to 0x2FF. [Figure 3.1](img/register-map.svg) shows the groups. A write to some registers starts work. Register 0x22E draws vertices. Register 0x010 ends the list.

![A bar with the numbers from 000 to 2DF, divided into nine groups](img/register-map.svg)

*Figure 3.1. The registers by number. Each group belongs to one unit of the GPU.*

## One command

A command has two words or more. The first word is the value. The second word is the header. It tells where the value goes. More values can come after the header. The next figure gives the fields of the header.

```bits
31      burst             # 1 writes the next registers. 0 writes the same register again.
30-28   not used          # Always 0.
27-20   more words        # The number of values after the header, 0 to 255.
19-16   byte mask         # The bytes of the register that change.
15-0    register          # The first register.
```

*Figure 3.2. The header word.*

The value comes before its header. Thus the first read of a command always has the same size: one pair of words. If a command has an odd number of words, add one empty word.

Here is a command from the list of a triangle. It sets the viewport.

```
0045e000 803f0041 38111112 00469000 3747ae14 00000000
```

The header is `803f0041`. It tells: start at register 0x041, write the next registers, change all bytes, three more words. The last word only makes the count even. This table gives the values.

| Register | Value | Meaning |
|---|---|---|
| 0x041 | 0x45E000 | Half of the width: 120 |
| 0x042 | 0x38111112 | 2 / width |
| 0x043 | 0x469000 | Half of the height: 200 |
| 0x044 | 0x3747AE14 | 2 / height |

*Table 3.1. The viewport command. The width is 240 and the height is 400, because the screen stands on its side in memory.*

These numbers are not the floats of the processor. The GPU uses 24-bit floats in most registers. [Chapter 4](04-vertices.md) gives their format.

## The list of one triangle

[Figure 3.3](img/list-words.svg) shows the first list of the triangle example. It has 1,096 words and two draws. The first draw clears the target. The second one draws the triangle.

![A grid of 1,096 squares. Most of them have the color of the vertex program.](img/list-words.svg)

*Figure 3.3. The list in its sequence, from the top left to the bottom right. Each square is one word. The color gives its use.*

The six red pairs are the draw commands of the two draws. All other words prepare them. More than half of the list loads the vertex programs, and each picture does this one time. After the clear, the triangle adds 170 words. This figure gives the first rule of the PICA200: a triangle has a low cost, and a change of state has a high cost.

The engine writes all lists through the small class `Words`. The function `one()` writes one register.

```cpp include/citrogx/commands.hpp
    void one(unsigned r, u32 value, unsigned mask = 15) {
        at_[0] = value;
        at_[1] = commandHead(r, mask, 0, false);
        at_ += 2;
    }
```

The function `run()` writes consecutive registers with one header. The function `repeat()` sends up to 256 values to a single register. Use it for a table whose data register stays at the same address.

## Add a draw to a list

If a port already manages the screen and the GPU queue, include `<citrogx/commands.hpp>` to use the same draw commands as the engine. The following example assumes that the shader, state and vertex buffers are ready. It appends a draw of two triangles to a list.

```cpp
citrogx::Words out(cursor, end);
if (!out.indexed(indexAddress - vertexBase, 6)) {
    return false;
}
cursor = out.at();
```

Both addresses are physical byte addresses. The offset must be even because each index takes two bytes. An indexed draw takes 30 words. A draw without indices takes 22 words. For example, `out.arrays(0, 6, 12)` draws two triangles from vertices 12 through 17.

Use `packedRows(first, count, data)` when the program already stores the floats of each uniform in GPU order, W, Z, Y, X. It can write all 96 rows. It starts a new command after row 64 of the upload. Pass a fourth argument of `-0x30` for the geometry shader. Use `rows()` for up to 64 rows in X, Y, Z, W order.

To change selected bytes, call `write(reg, mask, consecutive, values, count)`. Each of the four mask bits selects one byte. Pass `true` to advance through the registers or `false` to write one register repeatedly. Both `write()` and `repeat()` accept 1 to 256 values. A null pointer supplies zeroes.

The calls `indexed()`, `arrays()`, `write()`, `repeat()` and `packedRows()` check the space for the whole packet. They return `false` and leave the list unchanged if it cannot fit. Call `room()` before using the other writes. Keep four words for `finish()` at the end of a full list. The caller checks the source buffers, flushes the cache and submits the list.

### Reuse fixed packets

The compiler builds the draw templates in `<citrogx/packets.hpp>`. An indexed draw copies 30 words and fills the index buffer offset and count. A draw from an array copies 22 words and fills the count and first vertex. The templates have a count of zero. Always use `Words::indexed()` or `Words::arrays()` to put them in a list.

The same header holds all four choices for sampling texture 0 and all 33 brightness levels. Each choice has five words in register order. For example, a glyph mask supplies only alpha, and a darkening level of eight mixes half black into the result.

```cpp
if (!out.room(12)) {
    return false;
}
const auto& mask = citrogx::packets::texture(false, true);
const auto& shade = citrogx::packets::tone(-8);
out.run(citrogx::reg::kStage[0], mask.data(), 5);
out.run(citrogx::reg::kStage[1], shade.data(), 5);
```

For a fixed register and byte mask, `packets::masked<Register, Mask>(dst, value)` writes two words. The compiler sets the header. Use `packets::buffer0(dst, offset, low, high)` for the four words that bind the first vertex buffer. Reserve the space before either call. Both write to the address you pass and leave the list cursor alone.

### Example from a Nintendo DS port

A port can prepare native materials before it writes the list. Here is one mapping for a DS game with a W-buffer. Include `<citrogx/ds.hpp>` to calculate the constants and fog table. The port chooses these rules and keeps track of which registers have changed.

- **Texture and brightness.** Combiner 0 multiplies texture and vertex color. For an alpha mask, keep the vertex RGB and sample only the alpha. Combiner 1 mixes RGB toward white or black. Use `citrogx::ds::brightness(level)` for the constant. It limits the level to the range −16 to 16 and puts the strength in the alpha byte.
- **Fog.** For a perspective view, recover W from the projection at each window depth. Fit the 32 DS densities to the 128 intervals of the PICA fog table. Use `citrogx::ds::fogColor(bgr555)` to expand each five-bit channel to eight bits. This handles color fog. Alpha-only fog needs a separate path.
- **Faces and depth.** The DS face bits select front faces, back faces or both. Cull the opposite side or turn culling off. Skip polygons with both bits clear. With near depth equal to one, use a greater-than test for the scene and equality for a highlight drawn on the same surface.
- **Shadow volumes.** Mark visible receivers that must exclude their own shadow in stencil bit 7. Set bit 0 on a volume depth failure with color and depth writes off. Darken where the whole stencil byte equals 1, then clear bit 0. The value 129 keeps a marked surface out of the shadow.

For a projection with clip Z equal to `a*W + b`, the window depth is `p = -Z/W`. The table builder recovers W at 4,097 depths. It fits one line to 33 samples per interval. Neighboring intervals share one sample. Each endpoint stays between 0 and 1. The result approximates the DS curve, particularly where W changes quickly near the far plane.

```cpp
// densities is a std::array<std::uint8_t, 32> that outlives ramp.
citrogx::ds::FogRamp ramp{densities, fogOffset, fogShift};
float table[256], error;
ramp.lookup(a, b, table, &error);
```

The first 128 floats give the fraction of surface color at each interval's start. The other 128 give its change across the interval. The optional `error` measures the largest difference at a sample. Omit it to skip that calculation. Keep the table until the projection, offset, shift or densities change.

The [Nintendo DS guide](../ds.md) links these steps to the build tools, register writers, video queue and tests.

### Keep the draw order on two screens

A port can record both eyes and a lower screen in one queue. Before a clear or a transfer, close the list that draws the previous target. When you have the entire list, call `out.finishDraws()`. When the writer starts in the middle of a list, pass the length of the existing prefix in 32-bit words. The call writes eight or ten words. It flushes the color and depth caches, invalidates the framebuffer cache, clears early depth and aligns the end of the list. It returns false on a short buffer or an odd prefix. Do not call `finish()` again.

When two HUD layers contain the same sprites with binary opacity, draw the sprites once over transparent black. Sample that texture over the backdrop with premultiplied blending, draw the scene, then sample the sprite texture for the foreground. Reuse the surface until a sprite or its atlas changes.

The map may require a different order. Suppose a translucent background blends with a lower background, but must cover a sprite between them. Clear depth to zero. Draw visible sprite pixels with a depth of one half. Discard transparent pixels before writing depth. Draw the upper background twice at the same depth, with depth writes off. Use a greater-than test for the blended pass and an equality test for the opaque pass. This keeps a cloud that crosses the sprite from blending with it.

## State stays

A register keeps its value until a command changes it. If a second draw has the same material, its list has only the vertices, the matrix and the draw command. The engine remembers what it wrote. It writes a value only if the value changed. This table gives the size of common changes.

| Change between two draws | Words |
|---|---:|
| The address of the vertices | 2 |
| The draw command for indexed triangles | 30 |
| One matrix of three rows | 16 |
| The 20 matrices of a body | 244 |
| One texture image | 2 to 8 |
| Six combiner stages | 36 |
| Vertex color and fog | 16 |
| Vertex color, fog and one light | 36 |

*Table 3.2. The size of common changes in the engine.*

In the woods frame of Chapter 1, the median draw has 140 words. The full frame has 65,424 words, or 256 KB. The processor writes this memory for each picture and flushes it, and the GPU reads it. If a renderer sends less state, it saves time on the two sides.

[Figure 3.4](img/tp-castle-draws.jpg) shows the draws of a different frame. It has 321 draws and 206 KiB of commands.

| The picture | One color for each draw |
|---|---|
| ![A wolf with a small rider in a stone yard. A castle is behind the gate](img/tp-castle.jpg) | ![The same view in flat colors. The floor has one color, and the wolf has many](img/tp-castle-draws.jpg) |

*Figure 3.4. The gate of the castle in Twilight Princess.*

The floor covers 59 % of the screen, and it is one draw. The wolf and Midna are small, but they have 76 draws. Each group of bones must have its own matrices, and each material must have its own textures.

## The end of a list

The last command writes 0x12345678 to register 0x010. Then the GPU sends an interrupt with the name P3D. Two more writes must come before it:

```
00000001 000f0111      flush the caches of the target to memory
00000001 000f0110      remove the old content of these caches
12345678 000f0010      end
```

Send the size and the address of the list to the system with `GX_ProcessCommandList()`. Do not send a second list before the P3D interrupt of the first one. [Chapter 17](17-device.md) shows the queue that does this.

> [!CAUTION]
> End each list with this command and give it a size that is a multiple of 16 bytes. If not, the GPU stops, and you must start the console again.

## Two traps

**Sequence.** The GPU reads a list from start to end, but its units operate at the same time. A new target address can get to the framebuffer unit before the last pixels of the old target. Write register 0x111 before you change the target.

**Draw mode.** Set register 0x245 to 0 before a draw command and to 1 after it. In draw mode, write only registers of the vertex unit. The GPU can put other values into incorrect registers.

To find these faults, read the list. The engine can give you each list that it sends:

```cpp
citrogx::keepLists(sink, 1); // sink gets the words of the next picture
```

## A canvas for indexed 2D draws

A port with a tile atlas can submit its own batches through the [C interface](../../include/citrogx/canvas.h).
The port decides which tiles and sprites to draw and in which order. The canvas writes PICA200 registers on the calling thread. It owns the GX queue until exit. Run it separately from the scene renderer.

1. Start libctru graphics with RGB565 on both screens. Call `cgxCanvasInit` with a command budget in bytes, at least 4096 and a multiple of 16. Allocate the images once. A render target needs VRAM. Request depth to use D24S8.
2. Call `cgxCanvasBegin(false)` before changing data that the previous frame used. It waits for the queue. Use `true` only if you also need a VBlank wait.
3. Call `cgxCanvasTarget`. A clear fills the color buffer with a packed pixel and zeros depth and stencil. For RGBA5551, repeat the 16-bit value in both halves of the fill word. A target switch flushes writes before a later draw samples that image.
4. Call `cgxCanvasBind` for an atlas and its vertex buffer. Each vertex has three floats in clip space and two signed texture coordinates. The shader multiplies the latter by 1/4096. For a 512-pixel atlas, the center of texel x has integer coordinate 8x + 4. Change the clip-space offset to scroll a batch without changing its vertices.
5. Set a half-open scissor rectangle from the bottom left. For top-down rows [a, b) in a viewport of height H at y, use [y + H − b, y + H − a). Submit triangles with 16-bit indices. The canvas shares the indexed draw sequence with the scene renderer. It writes at most 64 words per batch after binding. Reserve space for setup, target changes, finalizers and presentation separately.
6. To use an object as a window, draw it with alpha testing and stencil replacement, with color and depth writes off. Test that bit in subsequent draws. Give a second bit to the previous layer's blend eligibility. Use a masked comparison and keep, replace or invert only that bit. The two masks can overlap on the same pixel.
7. For an LCD, use a rotated 240 × 400 or 240 × 320 target. `cgxCanvasQuad` takes top-left pixel rectangles. `cgxCanvasPresent` queues a transfer. Omit it for a screen that has not changed. Call `cgxCanvasEnd` even if recording failed. A failed recording discards the frame. Wait before reading results or freeing buffers.

Use linear memory for CPU transfers, vertices and indices. Clean CPU writes before recording. For readback, clean the destination first, call `cgxCanvasWait` after submission, then invalidate the CPU cache before reading. Keep descriptors and buffers alive throughout the frame. A frame accepts up to 64 GX jobs and 1536 canvas quads. Split long frames between independent passes, wait for completion and bind the target again without clearing it. Present only after the last pass.

### Check five-bit color

An integer mixer can truncate a weighted sum where the normalized target rounds it. Two independent factors in `CgxPaint` select source and destination weights. Its optional RGB subtraction biases the source before blending. The combiner clamps at zero, so check the input palette and both ends of the range before using this adjustment. A single bias cannot reproduce arbitrary integer arithmetic.

Build the 3DS example with `cmake --build build-3ds --target canvas_3dsx`. The [example](../../examples/canvas/main.cpp) makes all its inputs in memory and checks 27,648 pixel values. The lower screen reports UV, scissor, stencil, depth, ABGR, blend and small upload results. Press A to repeat or START to exit.

## Apply the canvas to a GBA port

The [equivalence guide](../gba.md) connects background tiles, object records, scanline changes and blend registers to native draw calls. It explains how to keep a shared tile until all its layers release it and how to split a picture before the command budget runs out. The [flow guide](../gba-flow.md) covers the CPU side of the port.

Run [GBA native](../../examples/gba/main.cpp) on the console or in Azahar. Check the four quadrants on the top screen and the result rows on the bottom. All 128 × 128 pixels have an independent expected value.

## Packed triangles and two displays

A port can produce a triangle list directly from tiles and sprite spans. Use
[raster.h](../../include/citrogx/raster.h) when the port supplies its own frame loop.
The raster and scene renderers each need exclusive use of GX.

1. Initialize gfx with two double-buffered RGB565 displays. Call `cgxInit` once.
2. Call `cgxBegin` to wait for the previous frame. Keep all borrowed inputs valid until that wait. Use a second set of vertices and atlas texels to prepare the next frame while the GPU reads the first set.
3. Use `cgxTarget` for a VRAM texture. Use `cgxDraw` to send triangles. A vertex uses 16 bytes, with four signed shorts for position, two signed shorts for texture coordinates and four color bytes. The vertex program converts pixel edges and divides the texture coordinates by 4096.
4. Call `cgxScreen` for each display that changes. Use `cgxBlit` and `cgxRect` in logical pixel coordinates. For a logical edge at (x, y), the physical edge is (240 − y, x). Raw triangles use physical coordinates.
5. Call `cgxEnd` once per successful begin, including after a draw error. Check its result. An error discards the queue. A successful submission swaps only the requested displays after the transfers finish.
6. Before releasing borrowed buffers, call `cgxWait` with a negative timeout, or check for success with a finite timeout. Then call `cgxShutdown` and exit gfx.

The [command writer](../../src/raster.cpp) closes a batch before a texture, pass or transfer changes. It writes the framebuffer flush and invalidate commands before finalizing the list. Each part has its own cache flush. A new draw explicitly sets both sampler enables, the six stages and the pixel tests. A color-only display pass disables depth access.

### Tint adjacent rectangles

Use `cgxBlitTint` for a texture in native channel order. The source and
destination use the same coordinates as `cgxBlit`. Supply a color in
`0xFFBBGGRR` order. The draw ignores the high byte and stays opaque.
Each vertex carries the color of its rectangle. Stage 0 multiplies the
texture and vertex RGB channels. For example, `0xFF808080` gives about half
intensity. Black texels stay black and white texels take the supplied color.

Consecutive native blits of the same texture share a draw even when the tint
changes. A batch with only white tints keeps the original texture operation.
For an image uploaded as `0xAARRGGBB`, use `cgxBlit` with `argb` set to true.

### Map layer rules to registers

| Input rule | PICA200 operation |
| --- | --- |
| Discard transparent texels | Test alpha greater than zero before stencil and depth. |
| Choose the visible background | Clear depth to zero and compare with GREATER. Reserve larger positive vertex depths for higher priorities. |
| Let the first opaque sprite claim a pixel even behind a background | Clear stencil bit zero. Test NOT_EQUAL against one with mask one. Keep on stencil failure and replace on both depth outcomes. |
| Add or subtract two planes | Bind RGBA8 images on units zero and one. Use the six stages below. |
| Start a new screen or read the last target | Flush the framebuffer, change the address and invalidate cached samples. |

### Keep five-bit arithmetic exact

[The RGB5 material](../../include/citrogx/rgb5.h) stores a five-bit channel n as
8n + 1 in each input plane. An alpha of 255 enables the operation on the first
plane or permits halving on the second. An alpha of 127 clears the flag.

Stage 0 saves the full sum or difference in the delayed combiner buffer. Stage 1
averages the original inputs for addition so a saturated sum does not lose a bit.
For subtraction it halves the clamped difference. Stage 2 selects the full or
half result with the second plane's flag. Stage 3 corrects the bias and decodes
the first plane's flag. Stage 4 selects the original or combined color. Stage 5
sets opaque alpha and can expand the range for a normalized output.

A truncating target drops three low bits. A normalized target can round 8n + 1
to a lower level near white. In the rounding variant, stage 3 subtracts two
units for half operations to place odd sums below the midpoint. Stage 5 adds
7/255 of the result to itself. Choose the variant by comparing pixels.
[The test](../../tests/rgb5.c) compares each result to integer arithmetic for
32 × 32 channel pairs, four flag pairs and 16 operations. It retries a pixel
mismatch with the rounding variant. A transfer failure fails the test.

In `raster.3dsx`, each LCD has six bars. They check the four quadrants in
reading order, the half-alpha overlay and the black border. Two more bars
appear at the lower right of the bottom LCD. The upper bar checks six tints
on white and black, a white tint and an ordinary blit on gray, and rejection
of invalid inputs. The lower bar reports the RGB5 comparison. Green means
success. Red means failure.

### Use the native SNES operations

The [source-port guide](../snes.md) maps tile, object, window, affine and
color operations to the public C functions. It also describes which work
belongs on ARM11, on PICA200 and on the build machine. Use `snes.3dsx`
to check the nine groups of operations with synthetic inputs.

## Resident draws and indexed quads

Use [draw.hpp](../../include/citrogx/draw.hpp) if you already own the vertex
streams and command lists. `draw::resident` binds the byte offset of stream
zero and appends the 16-bit indexed draw in a single bounded operation. It
needs 32 words. Pass `<true>` for triangle strips. A count below three, an
odd index offset or insufficient command space leaves the list unchanged.

For a glyph or sprite, write the top-left, top-right, bottom-right and
bottom-left vertices in that order. Share one index table between batches.

```cpp
#include <citrogx/draw.hpp>

constexpr unsigned capacity = 1024;
constexpr auto indices = citrogx::draw::quadIndices<capacity>();

bool drawSprites(citrogx::Words& list, unsigned vertexBytes,
                 unsigned indexBytes, unsigned quadCount) {
    return citrogx::draw::quads<capacity>(list, vertexBytes, indexBytes, quadCount);
}
```

Copy `indices` once to an aligned, GPU-visible allocation and flush it before
use. The table contains six 16-bit indices per quad. Both offsets are in
bytes relative to the active vertex base. Move the vertex offset between
batches and keep the index offset unchanged. With a 24-byte vertex,
this uses 96 bytes of vertex writes per quad instead of 144, plus 12 bytes
of shared index storage per quad of capacity. The maximum capacity is 16,384.

The stream-zero offset remains active after the draw. Restore it before
issuing an array draw relative to the old origin. The caller owns the
stride, attribute layout, buffer lengths, transfer fences and finalizer.
Keep buffers alive until the last list using them has completed. Do not
split or recycle a partially written list to recover from a rejected draw.

<!-- navigation -->

---

[← Memory](02-memory.md) · [Contents](README.md) · [Vertices →](04-vertices.md)
