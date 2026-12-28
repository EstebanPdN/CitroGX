# Water

![A surface of waves above its floor](img/open-29.svg)

**Water has almost no color. The player sees light on it, the floor below it and its movement. One material cannot hold all of this, thus the PICA200 draws the parts one after the other.**

The light spirits of Twilight Princess live in small lakes. [Figure 29.1](img/tp-lake-after.jpg) shows one of them, before and after the port had the correct light on the water.

| Before | After |
|---|---|
| ![A lake of light with wide pale lines on its floor](img/tp-lake-before.jpg) | ![The same lake with many small bright lines on its surface](img/tp-lake-after.jpg) |

*Figure 29.1. 48.6 % of the pixels agreed with the reference before the change, and 95.2 % after it.*

## Lines of light

The sun makes thin lines on a wave. They open, move and close. The game has no image with such lines. It reads one small image of gray clouds two times, with two scales and two speeds, and multiplies the results. [Figure 29.2](img/tp-shine-4.jpg) shows the steps in the spring.

| Wave 1 | Wave 2 | Wave 1 × wave 2 | Light after the test |
|---|---|---|---|
| ![A plane with soft gray clouds](img/tp-shine-1.jpg) | ![The same plane with sharp dark lines](img/tp-shine-2.jpg) | ![The product of the two pictures. It is darker](img/tp-shine-3.jpg) | ![A black picture with thin gray lines](img/tp-shine-4.jpg) |

*Figure 29.2. The two waves read the same image of 128 × 128 texels. Wave 1 uses a small level.*

The alpha test makes the lines. It keeps only the pixels with a product of 65 or less, as [Figure 29.3](img/shine-lines.svg) shows.

![Three charts of a curve and a limit. The parts below the limit are lines of light, and they move and change their width](img/shine-lines.svg)

*Figure 29.3. One row of the water at three moments. The waves move in different directions, thus the lines open and close.*

One stage is sufficient, and the blend adds the result to the screen:

```stages
RGB = C0  A = I0 × I1  # White light. Test: A is 65 or less.
```

*Figure 29.4. The material of the lines in the spring.*

> [!NOTE]
> The test comes after the texture reads. The draw writes only 1,887 pixels, but all 44,626 pixels of the water cost their time: 0.75 ms.

## A sum that starts again

The lake uses a second method. It adds 191 to the product *P* of the waves. On the GameCube, a sum above 255 starts again at 0. The test then keeps two ranges: 90 or less, and 240 or more. Thus each line has a bright border and a dark center.

A stage of the PICA200 stops at 255, and its alpha test has only one comparison. [Figure 29.5](img/lake-ranges.svg) compares the two machines.

![Three charts. The first has a sum that falls from 255 to 0. The second stops at 255. The third has two lines from two draws](img/lake-ranges.svg)

*Figure 29.5. The thick parts pass the test. Red is one draw and green is the second one.*

The port makes one draw for each range. The first draw subtracts 65, thus the lower range is at its correct position. The second draw makes 0 from all products above 65. This table follows six products through the two draws.

| Product *P* | 40 | 56 | 64 | 80 | 155 | 200 |
|---|---:|---:|---:|---:|---:|---:|
| GameCube: 191 + *P* | 231 | 247 | 255 | 15 | 90 | 135 |
| **Light on the GameCube** | **0** | **247** | **255** | **15** | **90** | **0** |
| Draw 1: *P* − 65, test ≤ 90 | 0 | 0 | 0 | 15 | 90 | fails |
| Draw 2: 189 + *P*, test ≥ 238 | fails | 245 | 253 | fails | fails | fails |
| **Light of the two draws** | **0** | **245** | **253** | **15** | **90** | **0** |

*Table 29.1. The stages of the second draw give a result that is 2 levels too low. Its limit is thus 238.*

The stream of the village has the same material with 223 as its constant. The first version of the port used one draw for it. In the film at the end of the game, this light is white, and [Figure 29.6](img/tp-ending-before.jpg) shows the result.

| One draw | Two draws |
|---|---|
| ![A woman with a baby sits near a stream. The stream is a white area](img/tp-ending-before.jpg) | ![The same picture. The stream shows gray and brown water](img/tp-ending-after.jpg) |

*Figure 29.6. All products above 32 give 255 with one draw. 56.9 % of the pixels agreed with the reference before the change, and 86.4 % after it.*

## The color of the bed

Deep water makes its bed darker. The first draw of the stream adds no light. It multiplies the screen by a factor:

```math
screen = screen \times factor
```

| The bed | Factor | The stream |
|---|---|---|
| ![A stream between two rocks. Its bed is pale](img/tp-stream-bed.jpg) | ![A white picture. The water is gray with white lines](img/tp-stream-factor.jpg) | ![The same stream. The water is darker, with bright lines](img/tp-stream-with.jpg) |

*Figure 29.7. White in the factor keeps the color of the bed.*

The factor has only two colors, but no stage of the PICA200 can select between two colors with a comparison. A large multiplication does the work:

```stages
RGB = I0 × D  # Wave 1.
RGB = before / 2 + 111
RGB = 4 × (I1 − before)  # Wave 2 − wave 1.
RGB = 4 × (before + before)  # 32 × the difference.
RGB = before + C0  # C0 is 200, 200, 210.
RGB = mix(white, before, fog)  # Far water changes nothing.
```

*Figure 29.8. Stages 2 and 3 multiply the difference by 32. A small positive difference becomes 255, and a negative one stays 0.*

Thus the factor is white where wave 2 is above wave 1. In all other areas it is C0, and the bed keeps 78 % of its red and green and 82 % of its blue.

## A floor that moves

The spring also bends the picture of its floor. One draw copies the screen into a texture. Then the mesh of the water reads this copy at coordinates that the CPU moved a little. [Figure 29.9](img/tp-water-mesh.jpg) shows the mesh and the movement of its corners.

[Chapter 30](30-refraction.md) gives the details of this method. The same draws make the ring around the horse and hot air above a fire.

| Mesh and movement of the corners, × 10 | Change in the picture, × 4 |
|---|---|
| ![Large violet triangles on the water of the spring, with a short red line at each corner](img/tp-water-mesh.jpg) | ![A black picture with fine lines in the area of the water](img/tp-water-change.jpg) |

*Figure 29.9. The largest movement is 2.6 pixels. 42,254 pixels of the picture change.*

[Figure 29.10](img/tp-water-ring.jpg) puts the parts together.

| The floor | With the lines of light | With the moved floor and the ring |
|---|---|---|
| ![A horse, its rider and a girl on a flat gray floor](img/tp-water-none.jpg) | ![The same scene with white lines on the floor](img/tp-water-shine.jpg) | ![The lines are softer and follow the waves](img/tp-water-ring.jpg) |

*Figure 29.10. Without its water, the spring is a dry floor.*

## Water that is far away

Far from the camera, one pixel covers many texels of the waves. This caused two faults in the port.

**Hard points.** A line of light becomes smaller than a pixel. The first copy had the size of the screen and no filter. Thus the moved floor showed each bright pixel as a hard point. The new copy has half the size on each axis, and the linear filter reads it. [Figure 29.11](img/tp-throne-after.jpg) shows the two versions.

| Copy with the size of the screen | Half of the size, linear filter |
|---|---|
| ![A hall with a path of water. The water has hard yellow points](img/tp-throne-before.jpg) | ![The same hall. The light on the water has soft areas](img/tp-throne-after.jpg) |

*Figure 29.11. The throne room of the Zoras. From one row to the next, the light changed by 19 % to 25 % of its value. With the new copy it is near the 8 % of the reference.*

**A gray sheet.** The small levels of an image contain means. The mean of black and white waves is gray, and gray can pass the test in all pixels. The far water of the lake had 58 % to 72 % of the full light, and the original has 31 %. Thus the port makes no levels for an image with this type of test. It uses only the levels on the disc.

## A sea to the horizon

The sea of The Wind Waker has no floor to show. It has a color, lines and waves, and it goes to the horizon. [Figure 29.12](img/cg-sea-scene.jpg) shows the sea of the example, which uses the same material.

![An island with a lighthouse, a boat and a pier in a blue sea with thin white lines](img/cg-sea-scene.jpg)

*Figure 29.12. The island of the example.*

### Rings of cells

The surface must have small triangles near the camera to show the waves. With cells of 1.25 units to the edge of the sea, the mesh has 524,288 triangles. The example uses five square rings. Each ring doubles the size of its cells, and all rings together have 8,192 triangles.

| From above | From the camera |
|---|---|
| ![A small square of fine cells in a larger square of larger cells](img/cg-sea-above.jpg) | ![Lines of triangles on the sea. They are large near the camera and dense at the horizon](img/cg-sea-camera.jpg) |

*Figure 29.13. Each color is one ring. The view contains 4,278 triangles.*

The height of each corner is the sum of four waves with different directions and speeds:

```cpp examples/scenes/island.cpp
float swell(float x, float z, float time) {
    return 0.055f * sine(0.55f * x + 0.20f * z + 1.3f * time) +
           0.045f * sine(-0.28f * x + 0.62f * z + 1.0f * time) +
           0.030f * sine(0.95f * x - 0.75f * z + 1.9f * time) +
           0.050f * sine(0.16f * x + 0.21f * z - 0.7f * time);
}
```

The mesh has 5,445 corners, and the CPU calculates about 35,000 sines in each step. Thus `sine()` reads a table of 512 values and mixes two of them. The picture stays the same.

Two rings share an edge, but the smaller cells have one more corner on it. [Figure 29.14](img/sea-gap.svg) shows this corner. If it uses its own height, there is a gap in the sea.

![Two drawings of a large cell and two small cells. In the first, corner B is below the line from A to C and shows a red gap](img/sea-gap.svg)

*Figure 29.14. The corner in the middle must be on the line between its neighbors.*

| Corner B with its own height | Corner B at the mean | Lines without small levels |
|---|---|---|
| ![Lines in the color of the sky on the blue sea](img/cg-sea-gap.jpg) | ![The same sea without the lines](img/cg-sea-joined.jpg) | ![Hard white points on the far sea](img/cg-sea-noise.jpg) |

*Figure 29.15. Two faults of the far sea. A gap of one pixel is sufficient to show the sky.*

The example gives the mean of A and C to B. The port of The Wind Waker does less work: the triangles of B use the index of A. Then the small triangle has no area, and the GPU removes it.

### One draw for all

On the GameCube, a third image moved the lines in each pixel. On the PICA200, a coordinate can move only at a corner. Thus the CPU adds a small sine to the coordinates, and the lines sway with the mesh.

The lines must have small levels, or the horizon becomes noise, as the last picture of [Figure 29.15](img/cg-sea-noise.jpg) shows. Here a mean is correct, because the material has no test.

The material has two images of lines, the color of the water and fog:

```cpp examples/scenes/island.cpp
//   0: lines = mix(D, C0, first)     deep = mix(1, C0 alpha, second)
//   1: lines * first                 deep * (1 - first)
//   2: D * deep + lines
//   3: fog
constexpr native::Look kSea =
    fogged(from(look({
                    {mix(Raster, Fixed, redOf(Image0)), mix(Raster, Fixed, redOf(Image1)), C0},
                    {times(Before, redOf(Image0)), times(Before, inverse(redOf(Image0)))},
                    {timesAdd(Raster, alphaOf(Before), Before), keep(Raster)},
                }),
                1, native::Generator::Texture1));
```

RGB and alpha do different work at the same time. RGB makes the white lines, and alpha makes the shade of the deep lines. [Figure 29.16](img/cg-sea-7.jpg) shows the nine values.

| Color of the water *D* | First lines *I0* | Second lines *I1* |
|---|---|---|
| ![Green water near the coast and blue water far away](img/cg-sea-1.jpg) | ![Black, with thin white lines](img/cg-sea-2.jpg) | ![Black, with thick white lines](img/cg-sea-3.jpg) |
| **Lines with color** | **Light that stays** | ***D* × light that stays** |
| ![Black, with pale blue lines](img/cg-sea-4.jpg) | ![White, with gray thick lines and black thin lines](img/cg-sea-5.jpg) | ![Water with dark lines](img/cg-sea-6.jpg) |
| **Sum** | **Fog** | **Result** |
| ![Water with white lines and dark lines below them](img/cg-sea-7.jpg) | ![Black, with white at the horizon](img/cg-sea-8.jpg) | ![The same water. The horizon is pale](img/cg-sea-9.jpg) |

*Figure 29.16. The dark lines are larger and move with a different speed. They look like shadows below the surface.*

This table shows three pixels.

| Step | On a line | Open water | Far water |
|---|---:|---:|---:|
| Color of the water *D* | 65, 142, 197 | 68, 158, 196 | 59, 108, 198 |
| Lines *I0*, *I1* | 48, 255 | 0, 0 | 31, 61 |
| Lines with color | 18, 31, 39 | 0, 0, 0 | 10, 15, 25 |
| *D* × light that stays | 42, 92, 128 | 68, 158, 196 | 49, 90, 165 |
| Sum | 60, 123, 167 | 68, 158, 196 | 59, 105, 190 |
| **With fog** | **60, 123, 167** | **68, 158, 196** | **77, 116, 193** |

*Table 29.2. Four of six stages and all three texture units make the sea.*

## Cost

These are the times of the draws in the spring:

```bars ms
Dark layer            0.70
Lines, low range      0.75
Lines, high range     0.63
Copy of the screen    0.64
Copy into a texture   1.82
Moved floor           0.38
Ring at the horse     0.11
Sparks                0.10
```

*Figure 29.17. The water of the spring costs 5.1 ms of 60 ms. This frame is from before the smaller copy.*

Two values are important:

- The two copies cost half of the time. The later version writes a quarter of these pixels.
- The high range writes no pixel in this frame, but its pixels cost their full time.

The frame Dusk also contains water, but the camera does not show it. Its copies and its mesh cost 3.9 ms and change no pixel. Before a copy, make sure that the box of the water is in the view.

## Faults

This table collects the faults of this chapter and one more.

| Fault | Cause | Correction |
|---|---|---|
| No lines on the lake, or a white stream | A sum starts again at 0 on the GameCube, and one test cannot keep two ranges | One draw for each range |
| Hard points on far water | A copy with the size of the screen, without a filter | Half of the size, linear filter |
| Gray light on far water | The levels contain means, and the test keeps them | No generated levels for this image |
| Lines of sky in the sea | A corner in the middle of a larger edge | The height of the edge |
| The ring bends near the camera | The CPU divided the coordinate at the corners | Divide by *w* in each pixel |

*Table 29.3. The last fault occurs on a large flat triangle near the camera.*

<!-- navigation -->

---

[← Depth of field](28-depth-of-field.md) · [Contents](README.md) · [Refraction →](30-refraction.md)
