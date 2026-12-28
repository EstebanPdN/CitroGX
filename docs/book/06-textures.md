# Textures

![A plane of colored squares, and smaller planes above it](img/open-06.svg)

**A texture gives each pixel a color from memory. The format, the size and the filter of a texture have more effect on the cost than all other decisions.**

The PICA200 has three texture units. Each unit reads one texture for each pixel. Thus a pixel can read three textures in one draw. A fourth unit makes patterns from a formula and reads no memory. The engine does not use it. [Figure 6.1](img/tp-woods-albedo.jpg) shows what the textures give to a picture.

![The woods without light, fog and shadow](img/tp-woods-albedo.jpg)

*Figure 6.1. The woods with only the first texture of each material. There is no light, no fog and no shadow. The combiners of the next chapter add all that is absent here.*

## Coordinates

A coordinate has two parts, s and t. The two parts go from 0 to 1 across the texture. The size of the texture has no effect: a texture of 32 texels and a texture of 1024 texels use the same numbers. [Figure 6.2](img/texture-rows.svg) shows the direction of t.

![A texture with its rows, and a small picture in the corner of a larger texture](img/texture-rows.svg)

*Figure 6.2. The first row in memory is at t = 1. A picture with an odd size stays at the start of the two axes.*

Each side must be a power of two from 8 to 1024. Put a picture of a different size at s = 0 and t = 0. Fill the rest with copies of its edge. If not, the filter mixes the edge with old memory.

The **wrap mode** gives the result for coordinates below 0 and above 1. The unit can repeat the texture, mirror it, or hold the last texel. Use *hold* for copies of the screen, letters and masks.

The texels are in tiles of 8 × 8, in the sequence of [Figure 5.4](img/coverage.svg). This function gives the position of a texel in memory:

```cpp include/citrogx/native_format.h
constexpr unsigned texelIndex(unsigned column, unsigned row, unsigned width) {
    constexpr auto spread = [](unsigned v) { return (v & 1) | (v & 2) << 1 | (v & 4) << 2; };
    return ((row >> 3) * (width >> 3) + (column >> 3)) * 64 +
           (spread(column & 7) | spread(row & 7) << 1);
}
```

## Formats

The GPU has 14 formats and no palette. A GameCube texture with a palette must get a new format. This table gives the formats and their use.

| Format | Bits | A texel holds | Use |
|---|---:|---|---|
| RGBA8 | 32 | 8 bits for each channel | Targets, copies, soft holes in color |
| RGB8 | 24 | Color | Pictures without holes |
| RGBA5551 | 16 | 5 bits of color, 1 bit of alpha | Leaves and fences |
| RGB565 | 16 | Color | Pictures with smooth gradients |
| RGBA4 | 16 | 4 bits for each channel | Smoke with color |
| LA8 | 16 | Light and alpha | Clouds, fog curves |
| HILO8 | 16 | Two values | Normals |
| L8, A8 | 8 | One value | Masks |
| LA4 | 8 | Two values of 4 bits | Letters |
| L4, A4 | 4 | One value | Small masks |
| ETC1 | 4 | Blocks of 4 × 4 | Ground, walls, wood |
| ETC1A4 | 8 | ETC1 and 4 bits of alpha | Leaves in many colors |

*Table 6.1. The 14 formats. A row with two names has two formats.*

A small format is faster than a large one, because the GPU moves fewer bytes. The gc3ds project measured a texture of 1024 × 1024 texels that is far from the camera.[^1] The next figure gives the result.

```bars Mpx/s
ETC1      117
RGB565    27
RGBA8     17
```

*Figure 6.3. Pixels each second from a large texture without small levels.*

[^1]: New Nintendo 2DS XL, October 2026. Source: the gc3ds project, file MEASUREMENTS.md.

## ETC1

ETC1 stores 4 × 4 texels in 8 bytes. The unit divides the block into two halves. Each half has one base color and one pair of steps. Each texel has two bits that select a step: up or down, small or large. The step changes red, green and blue by the same value. [Figure 6.4](img/etc1-block.svg) shows the result for four blocks.

![Four blocks of 4 by 4 texels, before and after the compression](img/etc1-block.svg)

*Figure 6.4. Four blocks of ETC1. A half with one hue is almost correct. A half with two hues gets the color between them, because a step changes only the brightness.*

Use ETC1 for a surface with one hue in each small area. Rock, grass and wood are good. Do not use it for letters, for a face at a short distance, or for a smooth sky.

## Small levels

A texture that is far away has more texels than pixels. The unit reads some texels and does not read the rest. The picture flickers when the camera moves, and each read goes to a new position in memory. **Mipmaps** correct the two faults. Each level has half the size of the level before it. The unit selects the level with approximately one texel for each pixel.

```math
\mathrm{level} = \mathrm{round}\left(\log_2 \max\left(|\Delta_x u|,\ |\Delta_x v|,\ |\Delta_y u|,\ |\Delta_y v|\right) + \mathrm{bias}\right)
```

The four values are the changes of the coordinates in texels. They go from the first pixel of a block of 2 × 2 pixels to the next pixel in x and in y. The chip uses the largest one, and not the length of the change. [Chapter 20](20-software-pica.md) shows how we found this rule in the pictures of a console.

[Figure 6.5](img/tp-woods-mips.jpg) gives each level a color, and the table after it counts the pixels.

![The woods with one flat color for each texture level](img/tp-woods-mips.jpg)

*Figure 6.5. The levels in the woods, one color for each level.*

| Level | 0 | 1 | 2 | 3 | 4 | 5 |
|---|---:|---:|---:|---:|---:|---:|
| Pixels | 57.4 % | 19.9 % | 13.7 % | 5.6 % | 2.4 % | 1.0 % |

*Table 6.2. The part of the pixels that read each level in this frame.*

All levels together add one third to the memory of a texture. They save much more time. In an area of Twilight Princess, mipmaps decreased the GPU time from 100.6 ms to 55.4 ms.[^2]

[^2]: The gc3ds project, for its GameCube emulator on a New Nintendo 2DS XL.

The **bias** moves the selection. A value of −1 selects a level with two times the detail. In this frame, the terrain uses −1 and the cliff uses −2. The ground gets more detail, and the unit reads more bytes. Do not use less than −1 for a surface that covers a large part of the screen.

The unit counts the texels of a level with 16 bits. An image that repeats after texel 32,768 becomes a streak, as [Chapter 36](36-failures.md) shows.

The unit can also read two levels and mix them. The line between two levels goes out of view, and each pixel reads two times as many texels. The mix is a small quantity darker than its two levels: their weights have a sum of 63 parts of 64.

## The filter

The unit reads four texels and mixes them by the distance to their centers. No public document gives its arithmetic. We found it in the memory of a New Nintendo 3DS. The console keeps the input and the output of each blur pass of a game. Thus each pixel is a test. [Figure 6.6](img/texel-filter.svg) gives the result.

![Four texels, a point between them, and the formula with its two weights](img/texel-filter.svg)

*Figure 6.6. The filter of the hardware. The distances have only 6 bits, and each product loses its lower part.*

The usual model with accurate fractions gave an incorrect value on 7.8 % of 77,096 glow pixels. With this formula, all pixels of a blur pass are equal to the pixels of the console. The software PICA200 of the engine uses it, and [Chapter 20](20-software-pica.md) shows the test.

The formula has two practical results. A blur loses some light in each pass, because each product goes down and does not go up. A texture that is 64 times larger on the screen shows its 64 steps as bands.

## Unit 0

Only unit 0 can do these three things:

- **Project.** The unit divides s and t by a third number for each pixel. The texture falls on the world like the light of a slide projector. Twilight Princess uses this for the shadows of clouds and trees, and for water that shows the scene below it.
- **Compare a shadow.** The unit reads a depth, not a color, and returns light or shadow. [Chapter 25](25-shadows.md) uses it.
- **Read a cube.** The unit selects one of six textures by a direction. The engine does not use this.

Plan your materials with this rule. A material can have one of these three effects, not two.

## Copies of the screen

A target of the engine has 256 × 512 pixels in memory and 240 × 400 on the screen. The coordinates cover the full memory. Thus the picture ends at s = 0.9375 and t = 0.78125. Read half a texel before this edge. If not, the filter mixes the edge with pixels that no draw wrote.

> [!CAUTION]
> Do not read a texture that is also the target of the draw. The unit has a cache, and the result changes with the sequence of the pixels.

<!-- navigation -->

---

[← Triangles](05-triangles.md) · [Contents](README.md) · [Combiners →](07-combiners.md)
