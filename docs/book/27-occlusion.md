# Occlusion

![A corner between a floor and two walls. The cells near the edges are dark](img/open-27.svg)

**A corner gets less light than an open surface. The depth buffer shows where the corners are, and seven small draws make them darker.**

Light comes to a point from all directions: from the sky, from the walls and from the floor. In a corner, the surfaces hide a part of these directions. This loss of light is **ambient occlusion**. [Figure 27.1](img/cg-corner-with.jpg) shows a table without and with it. The open areas keep their colors. With the dark borders, the book and the lamp stand on the wood.

| Without occlusion | With occlusion |
|---|---|
| ![A keeper with a blue hat behind a round table with a book, a cup and a lamp](img/cg-corner-none.jpg) | ![The same table. Soft dark borders are around the book, the cup and the foot of the lamp](img/cg-corner-with.jpg) |

*Figure 27.1. The room of the example.*

## Painted light

The two GameCube games do not have such a pass. Their artists painted the light. In Twilight Princess, the material of the ground has a second texture with soft shade, and one stage multiplies it by the color. [Figure 27.2](img/tp-paint-light.jpg) removes this texture.

| Without painted light | Painted light alone | The scene |
|---|---|---|
| ![Link and three children on bright grass before a wall of plants](img/tp-paint-none.jpg) | ![A white picture with gray shade on the wall and on the grass below it](img/tp-paint-light.jpg) | ![The same scene. The wall and the grass below it are dark](img/tp-paint-with.jpg) |

*Figure 27.2. The shade below the wall is a part of the world, not of the light.*

This method has almost no cost. Use it for all objects that do not move. But it has two limits. A figure gets no shade from the wall near it. A table that moves keeps the shade of its old position.

## The rule

A pass on the finished picture does not have these limits. It reads the depth buffer and looks for hollows. [Figure 27.3](img/corner-mean.svg) shows the rule.

![Three charts with three points on a line. On a plane, the mean is on the line. In a corner and at an outline, it is above the line](img/corner-mean.svg)

*Figure 27.3. Three depths in one row of the screen.*

Depth is linear across a flat surface on the screen. Thus the mean of two opposite neighbors is equal to the depth between them. This is true at all angles of the surface. In a corner, the mean is nearer:

```math
\Delta = \frac{D(x - 3) + D(x + 3)}{2} - D(x)
```

The value Δ gives the shade.[^1] At an edge that points to the camera, Δ is negative, and the combiner makes it zero. Thus only hollows get darker.

[^1]: The method is from 2006 and 2007. Thomas Luft, Carsten Colditz, Oliver Deussen. *Image Enhancement by Unsharp Masking the Depth Buffer*. SIGGRAPH, 2006. Martin Mittring. *Finding Next Gen: CryEngine 2*. SIGGRAPH, 2007.

## Read the depth

The engine reads the depth buffer as a texture with the format RGBA8. The 24 bits of a depth arrive in three bytes. [Figure 27.4](img/cg-byte-middle.jpg) shows them.

| Scene | High byte, × 64 | Middle byte | Low byte |
|---|---|---|---|
| ![A room with a keeper, a robot, a table and a stove](img/cg-byte-room.jpg) | ![A black picture. Only the two stools and the floor near the camera are gray](img/cg-byte-high.jpg) | ![The room in gray. The stools and the near floor are black](img/cg-byte-middle.jpg) | ![Fine black and white lines on all surfaces](img/cg-byte-low.jpg) |

*Figure 27.4. Near is white. The middle byte starts again at zero on the stools.*

No byte is sufficient alone. The high byte has only two values in this room. The middle byte has many values, but it starts again at zero when the high byte changes. The low byte changes too much from pixel to pixel. Thus the pass makes two clean ranges, as [Figure 27.5](img/depth-ranges.svg) shows.

![A chart of three curves. The far range falls from distance 256, the near range falls between 128 and 256](img/depth-ranges.svg)

*Figure 27.5. The two ranges join at 256 times the near distance of the camera.*

A combiner has no comparison, but it can multiply. Four stages multiply a byte by 4 four times. Then zero stays zero, and each other value stops at 1.

```stages
RGB = 4 × G   A = 4 × (G − 1/255)   # G is the high byte.
RGB = 4 × before   A = 4 × before
RGB = 4 × before   A = 4 × before
RGB = 4 × before   A = 4 × before   # 1 if G is above 0. 1 if G is above 1.
RGB = before + B   A = before.R × B + before   # B is the middle byte.
```

*Figure 27.6. RGB holds the far range, and alpha holds the near range.*

| Middle byte | Far range | Near range |
|---|---|---|
| ![The table in gray. Its near half is black](img/cg-range-middle.jpg) | ![The table in gray. Its near half is white](img/cg-range-far.jpg) | ![A black picture. The near half of the table goes from black to gray](img/cg-range-near.jpg) |

*Figure 27.7. The jump on the table is not in the two ranges.*

## Find the hollows

The small target has one texel for 2 × 2 pixels of the screen. One draw compares each texel with the texels three above and three below. A second draw adds the comparison to the left and to the right. Then a blur makes the result soft, as [Figure 27.8](img/cg-hollow-2.jpg) shows.

| Above and below, × 4 | Four neighbors, × 4 | After the blur, × 4 | Factor for the screen |
|---|---|---|---|
| ![White lines at the upper and lower edges of the book](img/cg-hollow-1.jpg) | ![White lines around the book, the cup and the lamp](img/cg-hollow-2.jpg) | ![The same lines, wide and soft](img/cg-hollow-3.jpg) | ![A white picture with soft gray lines](img/cg-hollow-4.jpg) |

*Figure 27.8. The open areas of the table are black in the first three pictures: no shade.*

This is the comparison:

```cpp src/post.cpp
constexpr native::Look kHollow = look({
    {mix(Image0, Image1, Fixed), mix(Image0, Image1, Fixed), kHalf},
    {addSigned(Before, inverse(Image2)), addSigned(Before, inverse(Image2))},
    {addSigned(Before, alphaOf(Before)), times(blueOf(Image2), Fixed), C0},
    {fourfold(subtract(Before, Fixed)), timesAdd(Image2, Fixed, Before), C0},
    {times(Before, Fixed), fourfold(subtract(redOf(Before), Before)), C1}, // C1 = strength in red.
    {fourfold(subtract(Before, alphaOf(Before))), keep(Fixed), Full},
});
```

1. Stage 0 calculates the mean of the two neighbors for each range.
2. Stage 1 subtracts the depth of the texel. A stage cannot hold a negative number, thus 1/2 stands for zero here.
3. Stage 2 adds the differences of the two ranges.
4. Stage 3 removes 1/2 and multiplies by 4. Its alpha holds the limit for the next rule.
5. Stages 4 and 5 multiply by the strength and remove the shade of other objects.

The next table follows three pixels of [Figure 27.1](img/cg-corner-with.jpg).

| Step | Table below the book | Open table | Wall |
|---|---:|---:|---:|
| High, middle and low byte | 1, 16, 200 | 1, 56, 118 | 0, 103, 66 |
| Far range, near range | 255, 15 | 255, 57 | 103, 0 |
| Shade before the blur | 48 | 0 | 0 |
| Shade after the blur | 20 | 0 | 1 |
| Factor for the screen | 0.91 | 1 | 1 |
| Color before | 174, 106, 58 | 168, 101, 54 | 138, 107, 127 |
| **Color after** | **160, 98, 53** | **168, 101, 54** | **138, 107, 127** |

*Table 27.1. Only the pixel in the corner changes.*

## Areas without shade

A simple comparison also makes incorrect shade. Three rules remove it:

1. **Other objects.** A figure in front of a far wall does not make a corner. If the mean is more than 5 % nearer, the pass removes the shade.
2. **The blur.** It moves shade across the outline of a near object. The last draw compares the blurred depth with the depth of the pixel. If the blurred depth is nearer, the shade goes away.
3. **The sun.** It comes from one direction, and a corner does not change it. If the alpha of the screen holds the sun, the pass keeps the shade away from bright pixels.

The last draw applies the rules 2 and 3 and multiplies the screen by the factor:

```stages
RGB = 4 × (blur.G − far)   A = 4 × (blur.B − near)   # Above zero: the blur is nearer.
RGB = before + before.A   A = 4 × scene.A   # Light of the pixel.
RGB = blur.R − before   # Shade that stays.
RGB = before × (1 − before.A)
RGB = 1 − before   # Factor for the screen.
```

*Figure 27.9. The material of the last draw. The blend multiplies the result by the screen.*

## An even step

The first version of this pass had a fault, and a frame of Twilight Princess showed it. [Figure 27.10](img/tp-floor-before.jpg) has dark bands on a flat floor.

| The scene | Shade of the first version, × 4 | Shade with an even step, × 4 |
|---|---|---|
| ![A wolf on the long stone floor of a castle](img/tp-floor-scene.jpg) | ![A white picture with gray bands across the floor](img/tp-floor-before.jpg) | ![The same picture without the bands. The stairs and the feet keep their shade](img/tp-floor-after.jpg) |

*Figure 27.10. The gate of the castle with the numbers of the pass.*

The small target had 128 × 256 texels for 240 × 400 pixels. Thus the step from texel to texel was 1.9 pixels, and each texel read the nearest pixel. Some steps were one pixel long, and others were two. On a wall, this has no effect. On a long floor, the depth changes much from row to row, and the comparison found corners on a flat surface.

In version 1.0, the target uses 120 × 200 of its texels, and each step is two pixels long. The bands are gone, and the pass writes 12 % fewer pixels. The file `tests/pictures.cpp` has a test with a long floor. Test each effect with a frame of a real game, because a small test scene does not show all faults.

[Figure 27.11](img/tp-stairs-with.jpg) shows a part of this frame with the correct pass. The game does not have this shade.

| Without the pass | Shade, × 4 | With the pass |
|---|---|---|
| ![A stone wall, a stair and a wooden fence](img/tp-stairs-none.jpg) | ![Gray areas at the foot of the wall and on the stair](img/tp-stairs-shade.jpg) | ![The same stair. The foot of the wall and the sides of the stair are darker](img/tp-stairs-with.jpg) |

*Figure 27.11. A program applied the numbers of `src/post.cpp` to the color and the depth of the frame.*

## Cost and limits

These are the targets of the pass:

```passes
ranges     126x210   # Reads the depth buffer.
both       126x210   # Moves the depths 5 % away.
hollows    126x210   # Above and below.
hollows    126x210   # Left and right.
blur       63x105
blur       126x210
```

*Figure 27.12. Six more columns and ten more rows hold the neighbors of the last pixels. The seventh draw changes the full screen.*

The GPU does not clear these targets. If a draw reads a texel that no draw wrote, old data shows as dark spots at one side of the screen.

The seven draws write 234,915 pixels. The formula of [Chapter 10](10-cost.md) gives 1.2 ms. With bloom in the same call, 16 draws cost 2.2 ms.

```cpp
gx::post({.corners = 0.8f});
```

The shade starts at 128 times the near distance of the camera. Above 1,500 times, the steps of the byte are too large, and the shade gets weak. Thus the near distance selects the area, as this table shows.

| Near distance | Shade from | Shade to |
|---:|---:|---:|
| 1 cm | 1.3 m | 15 m |
| 2 cm | 2.6 m | 30 m |
| 5 cm | 6.4 m | 75 m |
| 10 cm | 13 m | 150 m |

*Table 27.2. For a room, use a small near distance.*

## Faults

This table gives the faults of the two versions, in the Wind Waker port and in the engine.

| Fault | Cause | Correction |
|---|---|---|
| A dark outline around a figure at the sea | The pass read only the middle byte. Near the camera, it starts again at zero | Two ranges |
| Dark spots at the sides of the screen | The pass read old texels | Write more rows and columns |
| A dark area behind each figure | The mean of a far wall and a near figure | The limit of 5 % |
| Shade on the edge of a near object | The blur | Compare the blurred depth |
| Walls in the sun look dirty | The pass made each pixel darker | Hold the sun in alpha |
| Dark bands on a long floor | Steps of one and two pixels | One texel for 2 × 2 pixels |

*Table 27.3. Faults of occlusion and their corrections.*

<!-- navigation -->

---

[← Bloom](26-bloom.md) · [Contents](README.md) · [Depth of field →](28-depth-of-field.md)
