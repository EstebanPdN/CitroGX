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

Build the 3DS example with `cmake --build build-3ds --target canvas_3dsx`. The [example](../../examples/canvas/main.cpp) makes all its inputs in memory and checks 21,504 pixel values. The lower screen reports UV, scissor, stencil, depth, ABGR and blend results. Press A to repeat or START to exit.

## Apply the canvas to a GBA port

The [equivalence guide](../gba.md) connects background tiles, object records, scanline changes and blend registers to native draw calls. It explains how to keep a shared tile until all its layers release it and how to split a picture before the command budget runs out. The [flow guide](../gba-flow.md) covers the CPU side of the port.

Run [GBA native](../../examples/gba/main.cpp) on the console or in Azahar. Check the four quadrants on the top screen and the result rows on the bottom. All 128 × 128 pixels have an independent expected value.

<!-- navigation -->

---

[← Memory](02-memory.md) · [Contents](README.md) · [Vertices →](04-vertices.md)
