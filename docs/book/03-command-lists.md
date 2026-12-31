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

The engine writes all lists through the small class `Words`. The function `one()` writes one register:

```cpp src/words.hpp
    void one(unsigned r, u32 value, unsigned mask = 15) {
        at_[0] = value;
        at_[1] = commandHead(r, mask, 0, false);
        at_ += 2;
    }
```

The function `run()` writes a row of registers with one header.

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

<!-- navigation -->

---

[← Memory](02-memory.md) · [Contents](README.md) · [Vertices →](04-vertices.md)
