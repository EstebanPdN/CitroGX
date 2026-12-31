# Tests and blending

![Three gates in a row. Some pixels stop at a gate.](img/open-08.svg)

**After the combiners, a pixel must go through three tests. A pixel that fails costs almost as much as a pixel that you see.**

The sequence does not change: alpha, stencil, depth, blend. The first three can stop a pixel. The last one mixes the pixel with the picture. [Figure 16.5](img/tp-dusk.jpg) shows a forest, and [Figure 8.2](img/tests-path.svg) shows what this sequence costs in it.

![A man speaks in front of dark trees. A text box covers the lower part](img/tp-dusk.jpg)

*Figure 8.1. The forest of Twilight Princess at dusk. Its screen has 96,000 pixels. The GPU calculated 1,413,925.*

![A wide band of pixels becomes thinner at each test](img/tests-path.svg)

*Figure 8.2. The pixels of this frame. The GPU does the full work of three textures and six stages before the first test.*

## The alpha test

A tree has no triangle for each leaf. It has large flat pieces with a picture of leaves. The alpha of the texture tells where the leaf ends, and the test removes the rest. The two games use a limit of 128: half of the full value.

| The pixels that stay | The pixels that the test removes | Layers |
|---|---|---|
| ![Leaves of the far trees](img/tp-dusk-kept.jpg) | ![The empty areas around the leaves](img/tp-dusk-rejected.jpg) | ![The number of layers. The middle has the most](img/tp-dusk-leaves-overdraw.jpg) |

*Figure 8.3. The far trees of the same frame are one draw of 2,382 triangles. It makes 325,252 pixels and keeps 96,293. This draw costs 4.9 ms, one third of a picture at 60 Hz.*

Up to 14 pieces are on one pixel, and most of their area is empty. Three changes help:

- Cut the shape near the leaves. One more triangle costs as much as 27 pixels. If the cut removes more than that, it is faster.
- Use small levels for the texture. Then far leaves read the same small number of texels.
- Draw fewer pieces for a tree that is far away.

A pixel goes through the test or it does not. There is no half pixel, thus the edge of a leaf has steps. For objects that are near the camera, such as hair, blend the edge.

## The depth test

The depth buffer keeps the distance of the nearest surface for each pixel. The test keeps a new pixel if its depth is larger, because depth is 1 near the camera and 0 far from it.

The sequence of the draws has an effect on the number of hidden pixels. If the wall comes first and the figure after it, the GPU paints the two. If the figure comes first, the test rejects the wall behind it. But the rejected pixel still costs 85 % of a pixel that you see.[^1] Thus the gain is small.

[^1]: 4.16 ns against 4.91 ns on a New Nintendo 2DS XL. Source: the gc3ds project.

The PICA200 has a second test before the textures, with a small buffer for groups of pixels. The gc3ds project measured 24 full layers. With the nearest layer first, the time decreased from 11.98 ms to 0.99 ms. With the far layer first, nothing changed. The engine disables this test, because it keeps the sequence of the program. Use it for a scene that you sort.

## Overdraw

**Overdraw** is the mean number of layers on a pixel. No other single number tells more about the cost of a scene. The next figure shows it as a picture, and the table gives the numbers.

| Dusk | Spring |
|---|---|
| ![The number of layers at dusk. The text box is the brightest area](img/tp-dusk-overdraw.jpg) | ![The number of layers at the spring. The leaves are the brightest area](img/tp-spring-overdraw.jpg) |

*Figure 8.4. The number of layers on each pixel, as if all surfaces were glass. The box of the text has the most: up to 44 layers.*

| Frame | Mean | Most | Holes | Hidden |
|---|---:|---:|---:|---:|
| Dusk | 14.7 | 44 | 285,511 | 193,208 |
| Spring | 10.9 | 33 | 240,333 | 125,890 |
| Woods | 7.1 | 32 | 85,859 | 45,019 |

*Table 8.1. Overdraw in three frames of Twilight Princess, with all layers of the world, the shadows, the bloom and the interface. The last two columns count the pixels that the alpha test and the depth test removed.*

The GPU fills approximately 200 million pixels each second. This gives 33 full layers for a picture at 60 Hz, and nothing more. A scene with 15 layers uses almost half of the time before its first vertex and its first texel.

## Blending

A blend mixes the new color with the color in the target. Each of the two has a factor:

```math
\mathrm{result} = \mathrm{new} \times F_{\mathrm{new}} + \mathrm{old} \times F_{\mathrm{old}}
```

The next table gives the six blends that make almost all pictures in this book.

| Name | New | Old | Use in the two games |
|---|---|---|---|
| Opaque | 1 | 0 | Ground, bodies |
| Over | A | 1 − A | Clouds, shadows, letters |
| Lighter | A | 1 | Light on water, sparks |
| Multiply | 0 | new color | The color of water above its bed |
| Glow | 1 − old color | A | Bloom that does not go above white |
| Ready | 1 | 1 − A | A layer that has its alpha in its color |

*Table 8.2. The factors of the six blends. A is the alpha of the new pixel.*

### Give a masked sprite one opacity

Let the alpha test reject transparent texels. To fade the other texels together, select
`native::Factor::ConstantAlpha` for the source and `native::Factor::OneMinusConstantAlpha`
for the destination. Set `Surface::blendColor` to `0x66000000` for 40% opacity (102/255).
The alpha test still sees the alpha from the combiner. The blend uses the high byte of
the constant. For different factors on red, green and blue, use `ConstantColor` and
`OneMinusConstantColor`. Pack the bytes as `0xAABBGGRR`, with red in the low byte.

The two factors for alpha are separate. This gives the target a fourth channel for your own use. The engine keeps the light above white in it, and bloom reads it in [Chapter 26](26-bloom.md).

The chip rounds each of the two products before it adds them. If the color of a layer is below 43 and its alpha is 3, the layer adds nothing, because the product goes to zero. For a slow change, calculate the last color and draw it one time. Do not draw many thin layers.

## The stencil

Each pixel has 8 bits that have no meaning for the hardware. A draw can compare them, count with them, or set one of them. The screen does not show them.

The engine calls them **marks**. A shadow is a good example. The front of a dark volume adds one to each pixel that it covers. The back subtracts one. If a pixel keeps a count, it is in the shadow, and one last draw makes it dark. [Chapter 24](24-marks.md) shows the full method.

> [!CAUTION]
> Use marks only with a target that has a depth buffer. Depth and marks are in one word of memory.

## The sequence of a scene

Use this sequence. Then the tests remove the most pixels.

1. Clear color, depth and marks.
2. Draw the surfaces without holes, the largest and nearest first.
3. Draw the surfaces with holes.
4. Draw the sky. It paints only the pixels that nothing covers.
5. Draw shadows and marks.
6. Draw transparent surfaces, the farthest first.
7. Do bloom and the other passes on the full screen.
8. Draw the interface.

The two games draw their sky first, as on the GameCube. In the woods of [Figure 1.1](img/tp-woods-large.jpg), the sky costs 3.1 ms. The last picture shows no pixel of it.

<!-- navigation -->

---

[← Combiners](07-combiners.md) · [Contents](README.md) · [Copies →](09-copies.md)
