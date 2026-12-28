# Formats

![Five stacks of blocks. Each one is higher than the one before it, and the lowest is red.](img/open-c.svg)

**This appendix gives the bits of each texture, target, vertex and number that the GPU reads.**

## Texture formats

[Figure C.1](img/format-bits.svg) shows the 14 formats with their codes. The highest bit is at the left. A texel of more than 8 bits is little-endian, thus its lowest byte is first in memory. For RGBA8 the bytes are A, B, G, R.

![14 rows of colored cells, from 32 bits for RGBA8 to 4 bits for A4. The last column gives the memory.](img/format-bits.svg)

*Figure C.1. The bits of a texel. L goes to red, green and blue.*

Four rules apply to all formats:

- **Short channels.** The unit repeats the high bits of the channel in the free low bits. Thus 31 of 5 bits becomes 255, and 16 becomes 132.
- **Channels that are not there.** Color is 0 in A8 and A4. Blue is 0 in HILO8. Alpha is 255 in the formats without A.
- **Formats with 4 bits.** One byte holds two texels. The first texel is in the low half.
- **L8 and L4.** The engine uses their value as alpha too, as the GameCube does. The chip itself gives 255.

The test `everyTextureFormatDecodes` in `tests/pictures.cpp` contains one texel of each format with its result.

## One picture in four formats

A small format changes the picture. [Figure C.2](img/tp-format-rgba4.jpg) stores two pictures of 128 × 128 texels in four formats and reads them again. The first one is a part of a rendered frame of Twilight Princess. The second one is a part of our island.

| RGBA8, 64 KiB | RGB565, 32 KiB | RGBA4, 32 KiB | ETC1, 8 KiB |
|---|---|---|---|
| ![The face of Rusl from the side, in evening light](img/tp-format-rgba8.jpg) | ![The same face, almost without a change](img/tp-format-rgb565.jpg) | ![The same face with colored areas on the skin](img/tp-format-rgba4.jpg) | ![The same face with small blocks at the edges](img/tp-format-etc1.jpg) |
| ![The eye, 40 texels wide](img/tp-format-eye-rgba8.jpg) | ![The eye with small steps of color](img/tp-format-eye-rgb565.jpg) | ![The eye with large areas of one color](img/tp-format-eye-rgba4.jpg) | ![The eye in blocks of 4 by 4 texels](img/tp-format-eye-etc1.jpg) |
| ![The top of a lighthouse in front of a soft sky](img/cg-format-rgba8.jpg) | ![The same sky with thin bands](img/cg-format-rgb565.jpg) | ![The same sky with five wide bands](img/cg-format-rgba4.jpg) | ![The same sky with small bands, and blocks at the edges of the tower](img/cg-format-etc1.jpg) |

*Figure C.2. The same texels in four formats. The second row is 40 texels wide.*

The next table compares the results with the first column.

| Format | Memory | Face: mean | Face: largest | Lighthouse: mean | Lighthouse: largest |
|---|---:|---:|---:|---:|---:|
| RGB565 | 32 KiB | 1.7 | 4 | 1.5 | 4 |
| RGBA5551 | 32 KiB | 2.1 | 4 | 2.0 | 4 |
| RGBA4 | 32 KiB | 4.2 | 8 | 3.9 | 8 |
| ETC1 | 8 KiB | 2.9 | 73 | 2.6 | 84 |

*Table C.1. The difference to RGBA8, in levels of 255.*

ETC1 uses a quarter of the memory of RGBA4, and its mean difference is smaller. But its largest difference is approximately ten times as large. It occurs at an edge between two hues, such as the white and the violet of the tower. RGBA4 has the same small difference in each texel. The eye sees it as bands in the sky and as green areas on dark skin.

## The sequence in memory

A texture is a sequence of tiles of 8 × 8 texels. The tiles go from left to right and then down. The first row in memory is the top row of the picture. [Figure C.3](img/texel-order.svg) shows the sequence in one tile.

![Two squares of 8 by 8 numbered cells. The second one has four blocks with a red number each.](img/texel-order.svg)

*Figure C.3. The texels in one tile. ETC1 counts down each column.*

The smaller levels follow the first level with no space between them. The smallest level has 8 × 8 texels, which is one tile. The next table gives the memory of a square texture without smaller levels. All smaller levels together add one third.

| Size | 4 bits | 8 bits | 16 bits | 32 bits |
|---|---:|---:|---:|---:|
| 8 × 8 | 32 B | 64 B | 128 B | 256 B |
| 16 × 16 | 128 B | 256 B | 512 B | 1 KiB |
| 32 × 32 | 512 B | 1 KiB | 2 KiB | 4 KiB |
| 64 × 64 | 2 KiB | 4 KiB | 8 KiB | 16 KiB |
| 128 × 128 | 8 KiB | 16 KiB | 32 KiB | 64 KiB |
| 256 × 256 | 32 KiB | 64 KiB | 128 KiB | 256 KiB |
| 512 × 512 | 128 KiB | 256 KiB | 512 KiB | 1 MiB |
| 1,024 × 1,024 | 512 KiB | 1 MiB | 2 MiB | 4 MiB |

*Table C.2. The memory of a square texture. All 6 MiB of VRAM hold only one RGBA8 texture of 1,024 × 1,024.*

## A block of ETC1

The eight bytes of a block are one little-endian number of 64 bits. The next figure gives its fields for the mode with two separate base colors.

```bits
63-56   red             # 4 bits for half 1, then 4 bits for half 2
55-48   green           # The same for green
47-40   blue            # The same for blue
39-37   t1              # Step table of half 1
36-34   t2              # Step table of half 2
33      d               # 0: this mode. 1: 5 bits for half 1, then a change of 3 bits.
32      f               # 0: the halves are left and right. 1: top and bottom.
31-16   minus           # One bit for each texel: the step is negative
15-0    large           # One bit for each texel: the large step of the table
```

*Figure C.4. The fields of a block. Bit 16 and bit 0 are for texel 0.*

If *d* is 1, the base color of half 1 has 5 bits for each channel. Half 2 has the same color plus a signed change from −4 to 3. This mode is better for two halves with almost the same hue. The next table gives the steps. The texel is the base color plus or minus one of the two steps.

| Table | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Small step | 2 | 5 | 9 | 13 | 18 | 24 | 33 | 47 |
| Large step | 8 | 17 | 29 | 42 | 60 | 80 | 106 | 183 |

*Table C.3. The steps of ETC1, in levels of 255.*

An encoder tries all eight tables for each half, and it keeps the one with the smallest difference. It also tries the two directions of the halves and the two modes. A better encoder changes the base color by one step in each channel and tries again. The pictures of [Figure C.2](img/tp-format-rgba4.jpg) come from this method.

## Targets

A target has its own codes. This table gives them with the size of one full LCD, 240 × 400 pixels.

| Target | Code | Pixel | Full LCD | Notes |
|---|---:|---|---:|---|
| Color | 0 | RGBA8 | 375 KiB | The engine uses only this format |
| Color | 1 | RGB8 | 281 KiB | Not permitted. The console writes incorrect pixels |
| Color | 2 | RGBA5551 | 188 KiB | A blend reads alpha as 0 or 255 |
| Color | 3 | RGB565 | 188 KiB | No alpha |
| Color | 4 | RGBA4 | 188 KiB | Shows bands |
| Depth | 0 | 16 bits | 188 KiB | Not sufficient for a large view |
| Depth | 2 | 24 bits | 281 KiB | No stencil |
| Depth | 3 | 24 bits and 8 stencil bits | 375 KiB | The engine uses this format |

*Table C.4. The formats of targets. Registers 0x116 and 0x117 contain the code.*

A color and a depth target with 32 bits use 750 KiB. [Chapter 2](02-memory.md) shows the map of the VRAM with all targets of a stereo picture.

## Depth as a color

A draw can read a depth target as an RGBA8 texture. The corner shade of [Chapter 27](27-occlusion.md) and the focus of [Chapter 28](28-depth-of-field.md) use this method. The next figure gives the channel of each part.

```bits
31-24   stencil         # Red
23-16   depth, high     # Green. This byte changes each 1/256 of the depth.
15-8    depth, middle   # Blue
7-0     depth, low      # Alpha
```

*Figure C.5. One word of the depth target, and the channel that a draw gets.*

The filter must be *nearest*. A mix of two texels mixes each byte alone, and the result is not a depth.

## One color in five positions

The same color does not always have the same sequence of bytes. This table shows a color with red 0x11, green 0x22, blue 0x33 and alpha 0x44.

| Position | Word | Bytes in memory |
|---|---|---|
| Register: constant, border, fog, blend | 0x44332211 | 11 22 33 44 |
| Color of a vertex | 0x44332211 | 11 22 33 44 |
| Texel or target, RGBA8 | 0x11223344 | 44 33 22 11 |
| Fill of an RGBA8 target | 0x11223344 | — |
| LCD buffer, BGR8 | — | 33 22 11 |

*Table C.5. One color. If a picture is blue where it must be orange, two of these sequences are not equal.*

## Vertices

The next table gives the types of an attribute. The vertex program gets each number without a change: a byte of 255 is 255.0, and not 1. The program multiplies it by a constant.

| Type | Contents | Bytes | Values | In the engine |
|---:|---|---:|---|---|
| 0 | Signed byte | 1 | −128 to 127 | — |
| 1 | Byte | 1 | 0 to 255 | Color |
| 2 | Signed 16-bit number | 2 | −32,768 to 32,767 | Normal, matrix, movement, texture coordinates of a model |
| 3 | Float with 32 bits | 4 | All | Position, texture coordinates of a batch |

*Table C.6. The types of an attribute. An attribute has one to four numbers of one type.*

Put a 16-bit number at an even position in the vertex, and a float at a multiple of 4. If the layout has a different position, the GPU goes to the next correct one. [Figure 15.2](img/vertex-layouts.svg) shows the vertex layouts of the engine.

## Numbers in registers

Most registers do not use the floats of the processor. This table gives the other formats. The value is (1 + fraction) × 2^(exponent − middle).

| Format | Sign | Exponent | Middle | Fraction | Registers |
|---|---:|---:|---:|---:|---|
| float24 | 1 bit | 7 bits | 63 | 16 bits | Constants, half of the viewport, depth, clip plane |
| float31 | 1 bit | 7 bits | 63 | 23 bits | 2 / size of the viewport |
| float20 | 1 bit | 7 bits | 63 | 12 bits | Distance of a light |
| float16 | 1 bit | 5 bits | 15 | 10 bits | Position of a light, gas, edge of shadow maps |

*Table C.7. The short floats.*

The level bias of a texture is a signed number of 13 bits, and 256 is one level. An entry of the fog table has 24 bits: 11 bits for the value and 13 signed bits for the difference to the next one.

<!-- navigation -->

---

[← Combiner](b-combiner.md) · [Contents](README.md) · [From GX to PICA200 →](d-gx-to-pica.md)
