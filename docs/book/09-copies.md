# Copies

![A picture and its smaller copy, one above the other](img/open-09.svg)

**An effect reads the picture that is already there. A copy is one method to get it. If it is possible, read the target in place.**

The GPU can draw into a buffer and then read the same buffer as a texture. This one function gives bloom, blur, water, heat and corner shade. The task of the programmer is to move the smallest possible number of bytes.

## Four methods to move pixels

The GPU has three units that move pixels without a list. A draw is the fourth method. [Figure 9.1](img/copy-units.svg) compares them.

![Four boxes: fill, transfer, texture copy and draw, each with its time](img/copy-units.svg)

*Figure 9.1. The three units and the draw. The times are for one full screen.[^1]*

[^1]: Fill, transfer and layer: the gc3ds project, New Nintendo 2DS XL. The texture copy moves 600 to 900 MB each second.

- **Fill** writes one value of 16, 24 or 32 bits into a range. It clears color and depth in one third of the time of a draw.
- **Transfer** changes the sequence of the pixels from tiles to rows for the LCD. It can also change the format, or make the picture half as large with a mean of 2 × 2 pixels.
- **Texture copy** moves bytes and changes nothing. It can jump across a gap after each row of tiles.
- **Draw** a rectangle with the buffer as a texture. The stages can change the pixels in the same pass.

## The price of a job

Each use of these units is a **job**. A command list is a job too. The system gives the jobs to the GPU one after the other. At the end of each job, an interrupt goes to a system program, and that program starts the next job.

This step can cost more than the job. The Wind Waker port measured the time from the start of a job to its interrupt. The table gives the result.

| Job | Old 3DS, median | Old 3DS, minimum | New 3DS, 268 MHz |
|---|---:|---:|---:|
| Clear | 1.8 ms | 0.5 ms | 0.34 ms |
| Texture copy | 1 to 1.7 ms | 0.2 ms | Not measured |
| Transfer | 1.4 ms | 0.28 ms | 0.3 to 0.5 ms |

*Table 9.1. The time of small jobs. The difference between the first two columns is wait time.*

On the Old Nintendo 3DS, 65 to 73 % of the interrupts came on a grid of 2 ms. Random times give 20 to 35 %. The system program runs on the same core as the list builder, and it waits for its turn. On a New Nintendo 3DS, the builder has a different core, and there is no grid.

The port had up to six jobs for one picture: the clear, two parts of the list, two copies and the transfer. The current version has two. The list clears the targets and makes the copies with draws. The next figure gives the effect.

```bars ms | Up to six jobs | Two jobs
Castle    19.1  15.1
Ship      15.6  9.6
Tower     15.0  10.2
Sea       13.8  9.2
Temple    12.5  7.4
```

*Figure 9.2. The GPU time of one picture in five rooms of The Wind Waker on an Old Nintendo 3DS. The pictures did not change.*

CitroGX uses the same method. The clear is one rectangle at the far plane. It writes the color, the depth and the marks:

```cpp src/painter.cpp
    static constexpr Surface clear = hand::marked(
        hand::surface(one, hand::pixels(hand::Opaque, hand::Opaque, {Compare::Always, true})),
        Marks::Number, 0);
```

> [!NOTE]
> On a New Nintendo 3DS, the gain of the clear is zero: 0.34 ms for the job against 0.5 ms for the draw. The method is for the older console.

## Read in place

The engine does not copy the scene for bloom. The first small pass reads the target of the scene as a texture. There is one condition: the width of a texture is a power of two. Thus the target must have such a width too. The next figure shows what occurs if it does not.

| Rows of 240 pixels | The same memory, read as rows of 256 |
|---|---|
| ![Link and three children on grass](img/tp-inplace-240.jpg) | ![Diagonal bands with parts of the picture](img/tp-inplace-256.jpg) |

*Figure 9.3. A target of Twilight Princess with 240 pixels in each row. A texture unit cannot read it: each row of tiles starts two tiles too late.*

The engine gives its targets rows of 256 pixels. The viewport covers only 240 of them. The 16 pixels at the side cost 50 KiB for the two targets. In return, no effect must copy the scene. [Figure 9.4](img/cg-copy-color.jpg) shows the full texture.

![A scene with a keeper and a robot. Gray noise fills the area at the right](img/cg-copy-color.jpg)

*Figure 9.4. The color target as the texture unit reads it: 512 × 256 pixels after a turn. The area with noise is old memory that no draw cleared.*

Write three registers between the draw and the read:

```
00000001 000f0111      write the caches of the target to memory
00000001 000f0110      remove the old content of these caches
00010000 00040080      empty the cache of the texture units
```

Without the first one, the texture unit reads old tiles. Without the third one, it can use texels that it kept from an earlier read. The third one is also necessary each time that a unit gets a new address. [Chapter 19](19-texture-cache.md) gives an example of this fault: gray eyebrows.

## Depth as a picture

The depth target has 32 bits for each pixel: 24 bits of depth and 8 bits of marks. The texture unit does not know this format. It reads the same bytes as a color and gives each byte to one channel, as this table shows.

| Channel | Red | Green | Blue | Alpha |
|---|---|---|---|---|
| Content | Marks | Depth, high byte | Depth, middle byte | Depth, low byte |

*Table 9.2. A depth pixel that a texture unit reads as RGBA8.*

The next figure shows the three bytes of the scene in Figure 9.4.

| High byte × 64 | Middle byte | Low byte |
|---|---|---|
| ![Two flat gray levels](img/cg-depth-high.jpg) | ![Smooth gradients on each object](img/cg-depth-middle.jpg) | ![Thin lines like the lines of a map](img/cg-depth-low.jpg) |

*Figure 9.5. The high byte has only four values in this scene. The middle byte goes from 0 to 255 in each of them. The low byte looks like the lines of a map.*

Most of the scene has a high byte between 0 and 3, because depth is not linear. An effect must select the bytes that hold its range. The depth of field in [Chapter 28](28-depth-of-field.md) uses the middle byte for all that is far away. The corner shade in [Chapter 27](27-occlusion.md) uses two ranges.

> [!CAUTION]
> Do not filter the bytes of a depth picture. Between two adjacent pixels, the low byte can go from 255 to 0, and the mean of the two is an incorrect distance. Use *nearest* for these textures.

## Update a plane by rows

For an interface that changes in strips, use a 256 × 512 RGBA8 plane.
During a single-picture step, call `planeRows(firstRow, rows)` once. Both
arguments must be multiples of eight. The range must be nonempty and fit
inside the plane. Check the returned pointer before writing.

Write 256 words per row, left to right, in `0xRRGGBBAA` order. The first
word goes to column zero of `firstRow`. The engine tiles the new rows before
the first draw. The transfer unit does this for 64 rows or more. The worker
does it for a smaller range. Bind `planeImage()` to sample them with nearest filtering.
The top left corner is (0, 1). The bottom edge of the first 16 rows is
at *t* = 1 − 16/512.

For example, initialize the first 16 rows with `planeRows(0, 16)`. In a
later step, use `planeRows(8, 8)` to replace the lower eight rows. The
upper eight keep their previous pixels. Only sample rows you have already
written. The plane shares its storage with `Copy::Sharp`, so a sharp copy
can overwrite those pixels.

## Draw into a small layer

For a map or a panel, draw directly into a 128 × 128 RGBA8 image. In a
single-picture step, call `beginLayer()` and check that it succeeds. This
selects an unrotated target with a full viewport and scissor. With the
initial identity projection, the upper left corner is at (−1, 1).

Draw a background first. The layer starts with the old contents of the
buffer. Disable depth and stencil for all its draws. Call `picture()` to
restore the screen viewport and scissor, then set the screen camera again.
Only now bind `layerImage()` to a surface. The upper left texture coordinate
is (0, 1) and the lower right is (1, 0). Nearest filtering gives each texel
a 2 × 2 block of pixels when drawn at twice its size.

The two slots share `Copy::Soft`. A soft copy replaces both layers. To
resample at texel centers without asking the CPU for pixels, draw into slot
zero, call `picture()`, then call `beginLayer(1)` and draw columns with fixed
*s* coordinates from `layerImage(0)`. Call `picture()` and draw rows from
`layerImage(1)` with fixed *t* coordinates. Each slot holds 128 × 128 texels. The
[device check](../../tests/offscreen.cpp) shows the full image at its native
size and doubles the first 112 rows to fit the 240-pixel screen.

## Draw a menu in private

Use `beginStep(1)` and record the draws. Add a readback with `readPicture()`
for RGB565 or `keepPicture()` for a tiled RGBA8 texture. Save the value of
`step()`. Call `endOffscreenStep()` and check for success. Wait for
`waitDrawn(savedStep)` before you use the result.

The worker submits the lists and copies. It skips the final transfer to the LCD.
The previous LCD picture stays visible. The next visible step must draw the
scene again because the private step uses the same render target.
`awaitLatest()` waits for the last visible submission. Time measurements for
visible pictures exclude private steps.

The call rejects a step with zero or two pictures. Such a step stays open.
Call `endStep()` to submit it normally. See [the device check](../../tests/offscreen.cpp).

## Test each copy on the console

The port compared its copies with the targets, bit by bit, on a New Nintendo 3DS. Color and depth were the same in 35 of 35 pictures. The small copy differs from the mean of four pixels by 1.25 levels of 255 at most, because the filter rounds.

The same test found a fault. The first version had a small copy in the format RGB8, to save memory. The emulator showed correct pictures. On the console, almost all pixels were incorrect.

The manufacturer gives four formats for a target: RGBA8, RGBA5551, RGB565 and RGBA4. RGB8 is not one of them, but an emulator accepts it.

This table gives the faults of copies that the two ports and other projects found.

| Fault | Cause | Correction |
|---|---|---|
| Old tiles in the copy | The caches keep the pixels | Write 0x111 and 0x110 before the read |
| Texels of a different picture | The texture cache keeps them | Write bit 16 of 0x080 |
| A light line at the edge | The filter reads out of the picture | Read half a texel before the edge |
| An incorrect copy on the console only | A target in the format RGB8 | Use RGBA8 for each target |
| The console stops | A half-size transfer from 240 × 400 to 120 × 200 | Make the small picture with a draw |
| The console can stop | A transfer that writes less than 64 × 64 pixels | Tile the picture with the CPU, then use a texture copy |
| The system stops | A texture copy with a line below 192 bytes and a gap | Copy larger lines |

*Table 9.3. Faults of copies and their corrections.*

<!-- navigation -->

---

[← Tests and blending](08-tests.md) · [Contents](README.md) · [The cost of a picture →](10-cost.md)
