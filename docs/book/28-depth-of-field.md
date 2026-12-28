# Depth of field

![One picture in four sizes. The screen has fine pixels, and the last target has six large cells](img/open-28.svg)

**A lens keeps one distance sharp. A film uses this to show who is important. The PICA200 makes the same picture with a small soft copy and with its depth buffer, read as a color image.**

In its films, Twilight Princess makes all that is far away soft. Thus the player looks at the person in front, as [Figure 28.1](img/tp-focus-tower-after.jpg) shows.

| Without the pass | With the pass |
|---|---|
| ![Link looks up in front of a tower and a sky. All is sharp](img/tp-focus-tower-before.jpg) | ![The same picture. The towers are soft and Link is sharp](img/tp-focus-tower-after.jpg) |

*Figure 28.1. Two versions of the port on a New Nintendo 3DS. 73.4 % of the pixels agreed with the reference before the change, and 95.0 % after it.*

## A soft copy and its opacity

The effect does not blur the screen. It draws a soft copy above the sharp picture. The depth of each pixel sets the opacity of the copy:

```math
screen = soft \times a + screen \times (1 - a)
```

[Figure 28.2](img/tp-focus-opacity.jpg) shows the parts with the frame of the spring.

| The scene | Soft copy, 15 × 25 pixels |
|---|---|
| ![Link on his horse and a girl in front of a hedge and dark trees](img/tp-focus-scene.jpg) | ![The same scene as 375 large squares of color](img/tp-focus-sixteenth.jpg) |
| **Opacity of the soft copy** | **Result** |
| ![Link, the horse, the girl and the near ground are black. The trees are gray and white](img/tp-focus-opacity.jpg) | ![The hedge and the trees are soft. The persons are sharp](img/tp-focus-with.jpg) |

*Figure 28.2. The software GPU applied the pass of the port to a frame of the console. This frame has no depth of field in the game.*

## The soft copy

Four draws make the full effect:

```passes
quarter     60x100    # Three reads.
eighth      30x50     # One read.
sixteenth   15x25     # One read + 2 levels.
result      240x400   # Soft copy × opacity.
```

*Figure 28.3. The three targets have 7,875 pixels together. This is 8 % of the screen.*

The first draw makes one pixel from 4 × 4 pixels. A linear read gives the mean of four pixels, thus an accurate mean uses four reads. But a material has only three textures. [Figure 28.4](img/focus-taps.svg) shows the solution of the port.

![A square of 16 pixels with three red points on its diagonal. Each row and each column has 25 percent](img/focus-taps.svg)

*Figure 28.4. The points are 1.25 pixels apart. The three reads have the weights 86, 86 and 87 of 255.*

The next two draws read one point between four pixels. The GPU removes the fraction of each result. This costs half a level on average, and it occurs four times. Thus the third draw adds 2 levels.

> [!CAUTION]
> The picture of 15 × 25 pixels is in a texture of 16 × 32. At the last column, the linear filter also reads the column after it. Copy the last column and the last row one more time. If you do not, old data shows at two borders of the screen.

The last draw makes the 375 pixels as large as the screen. Its linear filter makes a slope between two pixels, and no squares stay. [Figure 28.5](img/tp-focus-eighth.jpg) shows the first two targets.

| 60 × 100 | 30 × 50 |
|---|---|
| ![The spring as small squares. The persons have clear shapes](img/tp-focus-quarter.jpg) | ![The spring as larger squares. The persons are spots of color](img/tp-focus-eighth.jpg) |

*Figure 28.5. The persons are in the soft copy too. The opacity removes them from the result.*

## A test without a comparison

[Chapter 27](27-occlusion.md) reads the depth buffer as an RGBA8 image. Green is the high byte and blue is the middle byte. The high byte is 0 for all that is farther than 256 times the near distance. For these pixels, the middle byte alone gives the depth.

The GameCube compares the high byte with a constant in one stage. The PICA200 has no such stage. Sums do the same work, because a stage stops at 255:

```stages
A = 4 × (G + G)  # 8 × G.
A = 4 × (before + before)  # 64 × G.
A = 4 × (before + before)  # 512 × G. All values from 1 to 255 become 255.
A = before + B  # B if G is 0.
A = 4 × (c − before)  # The slope, with c = 75. Never below 0.
A = before    RGB = soft copy  # The blend uses A.
```

*Figure 28.6. The six stages of the last draw. Stages 0 to 2 are a switch: 0 stays 0, and all other values become 255.*

[Figure 28.7](img/tp-focus-gate.jpg) shows the result of the stages with the gate of the castle.

| Opacity of the soft copy | Result |
|---|---|
| ![A black picture. The sky in the arch is white and the towers in it are gray](img/tp-focus-gate-opacity.jpg) | ![A wolf on a sharp stone floor. The castle in the arch is soft](img/tp-focus-gate.jpg) |

*Figure 28.7. The near distance is 5 units. Thus the slope starts at 4,370 units.*

This table follows five pixels of the frame.

| Step | Wolf | Stairs | Path | Castle | Sky |
|---|---:|---:|---:|---:|---:|
| High byte G, middle byte B | 3, 87 | 0, 112 | 0, 48 | 0, 31 | 0, 0 |
| Stages 0, 1 and 2 | 24, 192, 255 | 0 | 0 | 0 | 0 |
| Stage 3 | 255 | 112 | 48 | 31 | 0 |
| Stage 4 | 0 | 0 | 108 | 176 | 255 |
| Color before | 41, 44, 44 | 54, 67, 77 | 109, 67, 35 | 117, 87, 61 | 183, 152, 126 |
| **Color after** | **41, 44, 44** | **54, 67, 77** | **94, 66, 43** | **111, 84, 61** | **164, 136, 109** |

*Table 28.1. The alpha test removes the pixels with opacity 0. The wolf and the stairs keep their colors.*

## Where the soft part starts

The constant *c* of stage 4 sets the start of the soft part. It is at 65,536 / *c* times the near distance. The game calculates *c* from the distance *d* between the camera and the person that it shows:

```math
c = 75 \times (1 - clamp(\frac{d}{k \times 60 / fovy} - 0.8,\ 0,\ 1))
```

In a film, *k* is 80 units. Link has a height of approximately 100 units. Thus the effect is full when the camera is nearer than 64 units, and it is off from 144 units. A film can also set *c* directly. [Figure 28.8](img/focus-ramp.svg) and [Figure 28.9](img/tp-focus-with-120.jpg) compare three values.

![A chart with three curves. With 135, 75 and 35, the opacity starts at 485, 874 and 1,872](img/focus-ramp.svg)

*Figure 28.8. The opacity for the persons and the objects in the spring. The near distance is 1 unit.*

| *c* = 35 | *c* = 75 | *c* = 135 |
|---|---|---|
| ![Only the trees are a little soft](img/tp-focus-with-220.jpg) | ![The hedge and the trees are soft](img/tp-focus-with.jpg) | ![The girl is soft too. Only Link and the horse are sharp](img/tp-focus-with-120.jpg) |

*Figure 28.9. The soft copy changes 33 %, 62 % and 86 % of the pixels.*

The value moves a tenth of its remaining distance in each step of the game. Thus the effect starts and stops softly.

The game can also make the near part soft. Then stage 5 gives 1 − *A*, as [Figure 28.10](img/tp-focus-near.jpg) shows.

| The frame | Near part soft |
|---|---|
| ![A man with a sword on his back in front of leaves](img/tp-focus-dusk.jpg) | ![The same frame. The man is soft and the leaves behind him are sharp](img/tp-focus-near.jpg) |

*Figure 28.10. The scene Dusk with a sharp background.*

## Cost

The four draws write 103,875 pixels. The formula of [Chapter 10](10-cost.md) gives 0.55 ms. None of the twelve frames of this book uses the pass, thus there is no measured time.

The game can set the effect in a scene where nothing is far away. Then the last draw costs its full time and changes no pixel. The port prevents this:

1. It reads the depth of the last picture: all columns at first, then a tenth of them for each picture.
2. It finds the most distant value.
3. If this value is nearer than the start of the slope, it does not draw the effect.
4. If the camera jumps, it reads all columns again.

## The version of the engine

The Wind Waker port uses the depth test for the switch. It draws the soft copy as a rectangle at depth 1/256. The test keeps only the pixels behind this depth, and there the middle byte is sufficient. Thus one stage does the work of six:

```cpp
// The opacity is 1 − middle byte − constant.
constexpr native::Look kFocus = look(
    {{keep(Image0), subtract(inverse(blueOf(Image1)), Fixed), C0}});

gx::copyPicture(gx::Copy::Soft, 0, 0, 400, 240);
gx::copyPicture(gx::Copy::Depth, 0, 0, 400, 240);
gx::Surface s = surface(kFocus, pixels(Over, Depth{Nearer, false}));
s.image[0] = &softCopy, s.image[1] = &depthCopy;
```

[Figure 28.11](img/cg-focus-with.jpg) shows this version. The soft copy has half of the resolution in each direction, thus the blur is small.

| Without the pass | 1 − middle byte | With the pass |
|---|---|---|
| ![A cave with a robot, a fire and an opening to the sea. All is sharp](img/cg-focus-none.jpg) | ![The rock behind the fire is gray and the opening is white. The near objects keep their colors](img/cg-focus-amount.jpg) | ![The rock, the opening and the horizon are soft. The robot and the fire are sharp](img/cg-focus-with.jpg) |

*Figure 28.11. The near distance is 1.9 cm. Thus the soft part starts at 4.9 m, behind the fire.*

In this version, the near distance of the camera is a part of the effect. [Chapter 27](27-occlusion.md) gives the distances for four values.

## Faults

This table shows two faults of the first versions and one limit that stays.

| Fault | Cause | Correction |
|---|---|---|
| Steps in the soft part | The first version put rectangles into the depth buffer, each with one opacity | The six stages above. The mean error went from 0.61 to 0.50 levels. Without the effect it is 2.37 |
| Full cost without an effect | Nothing in the scene was behind the start of the slope | Read the depth of the last picture |
| A border in the colors of the person | The soft copy contains the person too | None. The reference has the same border |

*Table 28.2. The mean error compares 42 pictures with the reference.*

The soft copy is one picture for all distances. A real lens gives a wider blur to a more distant object. Here the opacity changes, not the width, and the player sees the difference only in the middle of the slope.

<!-- navigation -->

---

[← Occlusion](27-occlusion.md) · [Contents](README.md) · [Water →](29-water.md)
