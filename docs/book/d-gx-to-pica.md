# From GX to PICA200

![A high stack of plates and a red arrow to a stack of six plates](img/open-d.svg)

**GX is the graphics library of the GameCube. This appendix gives the replacement for its functions, and methods for the functions that the PICA200 does not have.**

## Two chips

The two games of this book come from the GameCube. This table compares its chip with the PICA200.

| | GameCube | Nintendo 3DS |
|---|---|---|
| Clock of the GPU | 162 MHz | 268 MHz |
| Calculation for a vertex | Fixed functions with eight lights | A program |
| Stages in one draw | 16 | 6 |
| Images in one draw | 8 | 3 |
| An image moves a second image | Yes | No |
| Numbers between two stages | −1,024 to 1,023 | 0 to 255 |
| Color target | 24 bits: RGB8, or RGBA6 with alpha | 32 bits: RGBA8 |
| Depth and stencil | 24 bits, no stencil | 24 bits, 8 bits of stencil |
| Byte order | The high byte is first | The low byte is first |

*Table D.1. The two chips.*

The adapter for GX ports has a table with [each function and its replacement](../gx.md), the [materials and tests](../gx-state.md), and the [geometry](../gx-geometry.md). This appendix explains the differences behind that table. Three facts help a port:

- **The projection matrix stays the same.** The two chips keep the points with *z* from −*w* to 0.
- **The sequence of the corners stays the same.** A front side goes clockwise.
- **The idea of a stage is the same.** A material of the GameCube is a sum of stages, and not a program.

One fact is different: on the GameCube, a near pixel has a small depth. On the 3DS, it has a large depth. Thus "less" becomes "greater" in each depth test.

## Stages

A GX stage has four inputs and one equation. [Figure D.1](img/tev-stage.svg) compares it with a stage of the PICA200.

```math
\left(d \pm \left((1 - c)\,a + c\,b\right) + \mathrm{bias}\right) \times \mathrm{scale}
```

![Two rows of boxes. The upper row has four inputs and five steps. The lower row has three inputs and four steps.](img/tev-stage.svg)

*Figure D.1. The steps of one stage on the two chips.*

If a GX stage does not use all four inputs, one stage of the PICA200 is usually sufficient. The next table gives this stage. The names are those of `hand.hpp`.

| The GX stage uses | Result | CitroGX |
|---|---|---|
| *d* | d | `keep(d)` |
| *b*, *c* | b · c | `times(b, c)` |
| *a*, *b*, *c* | From a to b, by c | `mix(a, b, c)` |
| *b*, *c*, *d* | b · c + d | `timesAdd(b, c, d)` |
| *a*, *c*, *d* | a · (1 − c) + d | `timesAdd(a, inverse(c), d)` |
| *a*, *d* | a + d | `add(a, d)` |
| *a*, *d*, minus | d − a | `subtract(d, a)` |
| *a*, *d*, bias −128 | a + d − 128 | `addSigned(a, d)` |
| All four | mix + d | `mix(a, b, c)`, then `add(Before, d)` |
| Bias +128 | The result + 128 | One more stage: `add(Before, Fixed)` |
| Scale 2 or 4 | The result × 2 or × 4 | `doubled()` or `fourfold()` |
| Scale ½ | The result × ½ | One more stage: `times(Before, Fixed)` |

*Table D.2. One GX stage in CitroGX.*

A stage that reads only constants uses no stage on the 3DS, because the CPU can calculate it one time for each surface. The member `Look::derived` holds 12 such results. A mix of two constants with the light also uses no stage. The function `raster()` gives it to the vertex program.

These two rules make one stage free for the fog, which is a separate unit on the GameCube. The Wind Waker shows the result. Its models have 8,494 different materials. The next figure counts their stages before and after the conversion.

```bars | GameCube | 3DS
1 stage     977    693
2 stages    5549   5601
3 stages    1615   1056
4 stages    319    965
5 stages    24     136
6 stages    10     43
```

*Figure D.2. The materials of The Wind Waker by their number of stages. The mean went from 2.2 to 2.3, and 8,051 of the materials have fog in it.*

Twilight Princess uses more stages for each material. [Chapter 7](07-combiners.md) shows the hair of Midna, which fills all six.

## Textures

The converter changes the format and the sequence of the texels. This table gives the format for each GX format.

| GX | Bits | PICA200 | Notes |
|---|---:|---|---|
| I4, I8 | 4, 8 | L4, L8 | The value is alpha too |
| IA4, IA8 | 8, 16 | LA4, LA8 | Exchange the two halves. GX has alpha in the high half |
| RGB565 | 16 | RGB565, or ETC1 | ETC1 has a quarter of the size |
| RGB5A3 | 16 | RGBA5551, RGBA4 or ETC1A4 | A GX texel has 5 bits for each color, or 4 bits and 3 bits of alpha |
| RGBA8 | 32 | RGBA8 or ETC1A4 | Keep RGBA8 for numbers and soft light |
| C4, C8, C14X2 | 4, 8, 16 | ETC1, ETC1A4 or RGB565 | The PICA200 has no palette |
| CMPR | 4 | ETC1, or RGBA5551 with holes | ETC1 has no alpha |

*Table D.3. The texture formats of GX.*

If a game changes the colors of a palette, make one image for each palette. If the image is a mix of two colors, use L4 and two stages: `times(Image0, Fixed)` and `add(Before, Fixed)`. The game can then change the two colors in each step.

## Functions

The next table gives the functions of a usual GX program with their replacement. [Appendix E](e-functions.md) gives all functions of the engine.

| GX | CitroGX |
|---|---|
| `GX_LoadProjectionMtx` and the view matrix | `camera(slot, view, projection)` |
| `GX_LoadPosMtxImm` | `Pose`. One draw reads up to 20 matrices |
| `GX_SetViewport`, `GX_SetScissor` | `viewport()`, `scissor()`, on a screen of 400 × 240 |
| `GX_Begin`, `GX_Position3f32`, `GX_End` | `quads()` or `batch()` |
| `GX_CallDispList` | `mesh()`, or `copies()` for many equal objects |
| `GX_LoadTexObj` | `Surface::image` |
| `GX_SetTevColorIn`, `GX_SetTevColorOp`, `GX_SetTevOrder` | `look()` with its stages |
| `GX_SetTevColor`, `GX_SetTevKColor` | `Surface::colors` |
| `GX_SetChanCtrl`, `GX_LoadLightObjImm` | `Surface::channel`, `Surface::light` with two lights |
| `GX_SetTexCoordGen`, `GX_LoadTexMtxImm` | `from()` with a `Generator`, and `Surface::texture` |
| `GX_SetAlphaCompare` | `alphaWord()` with one compare |
| `GX_SetZMode` | `NoDepth`, `DepthTested`, `DepthWritten` |
| `GX_SetBlendMode` | `Opaque`, `Over`, `Lighter`, `Added`, `Multiplied` |
| `GX_SetCullMode` | `native::Cull` |
| `GX_SetFog`, `GX_SetFogRangeAdj` | `fogged()`, `fogStart`, `fogEnd`, `fogRound` |
| `GX_SetTexCopySrc`, `GX_CopyTex` | `copyPicture()`, `keepPicture()` or `silhouette()` |
| `GX_SetCopyClear`, `GX_CopyDisp` | `clearColor()`, `endStep()` |
| `GX_PeekZ` | `askDepth()`. The answer comes some steps later |
| `GX_DrawDone` | `waitDrawn()` |

*Table D.4. GX functions and their replacement.*

The largest change is time. A GX function acts on the chip immediately. CitroGX writes records, and a worker makes the list later, as [Chapter 11](11-architecture.md) shows. Thus the memory of a surface, a pose or a vertex must stay the same until `drawn()` returns true for its step.

## Functions that the PICA200 does not have

This table gives the methods of the two ports for the other functions.

| GX function | Method on the 3DS | Example |
|---|---|---|
| An image moves a second image | Move the corners of a mesh, or store the moved images | The barrier, [Chapter 30](30-refraction.md) |
| A sum that starts again at 0 | One draw for each range of the sum | The lake, [Chapter 29](29-water.md) |
| A stage that compares two values | Stages with scale 4 that stop at 0 and 255 | The focus, [Chapter 28](28-depth-of-field.md) |
| Numbers above 255 | Send a quarter of the light, and use scale 4 in a stage | The woods, [Chapter 7](07-combiners.md) |
| Four or more images | A second draw with "nearer or the same" | The robot, [Chapter 14](14-materials.md) |
| A register for all later stages | Change the sequence of the stages, or use `Kept` | The ground, [Chapter 7](07-combiners.md) |
| Fog after the last stage | A fog texture and one stage, or fog in the vertex | [Chapter 21](21-fog.md) |
| Eight lights | The CPU selects the two strongest lights for each object | [Chapter 23](23-vertex-light.md) |

*Table D.5. Other methods for the same picture.*

The PICA200 also has three functions that GX does not have, and they make the new effects of this book. The stencil buffer marks an area of the screen for the shadows of [Chapter 24](24-marks.md). The alpha of the screen has 8 free bits, and the stronger sun of [Chapter 35](35-stronger-sun.md) stores its light there. The depth target is a texture without a copy, and the corner shade of [Chapter 27](27-occlusion.md) reads it.

<!-- navigation -->

---

[← Formats](c-formats.md) · [Contents](README.md) · [Functions →](e-functions.md)
