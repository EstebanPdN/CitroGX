# Mist and particles

![Tall planes with particles stand around a red block above a floor](img/open-31.svg)

**A particle is a small picture in the air. The number of particles does not set its cost. The number of layers on each pixel sets it.**

In Twilight Princess, dark dust moves in front of the castle. [Figure 31.1](img/tp-dust.jpg) shows it in the scene and alone.

| The scene | A part of it, × 3.2 | The dust alone |
|---|---|---|
| ![A wolf in front of a castle gate at dusk](img/tp-dust-scene.jpg) | ![Dark squares in front of a brown sky with two towers and two chains](img/tp-dust-near.jpg) | ![Small dark squares on a pale ground](img/tp-dust.jpg) |

*Figure 31.1. The dust is 200 squares in one draw. Each square turns in the air, thus some of them are thin.*

The cave of this book has mist of 64 squares. They are large, and they cover each other, as [Figure 31.2](img/cg-mist-layers.jpg) shows.

| Without mist | With mist | Layers on each pixel |
|---|---|---|
| ![A robot near a fire in a cave with an opening to the sea](img/cg-mist-none.jpg) | ![The same cave with violet mist in its lower part](img/cg-mist-direct.jpg) | ![Areas in dark blue, violet, red and yellow](img/cg-mist-layers.jpg) |

*Figure 31.2. A pixel has 13.9 layers in the mean. Dark blue has the smallest number. Yellow has the largest number, which is 30.*

The dust has three times more squares than the mist. But this table shows that the mist costs 28 times more.

| | Dust | Mist |
|---|---:|---:|
| Squares | 200 | 64 |
| Vertices | 800 | 256 |
| Pixels written | 241 | 1,330,567 |
| GPU time | 0.25 ms | 7.1 ms |

*Table 31.1. The console measured the dust. The formula of [Chapter 10](10-cost.md) gives the time of the mist.*

Each layer reads the color of the target, mixes it and writes it again. The 64 squares fill the full screen 13.9 times.

## A square that looks at the camera

A square that turns shows that it is flat. This is good for dust, but not for smoke. Smoke uses squares that are always parallel to the screen. [Figure 31.3](img/facing-square.svg) shows the two directions that make their corners.

![A square stands between a camera and a floor. A red arrow and a white arrow go from its middle to its edges](img/facing-square.svg)

*Figure 31.3. The two directions are the same for all particles of a picture.*

The camera gives these directions. The vector `back` goes from the middle of the picture to the camera. Two cross products give the other two:

```cpp examples/scenes/cave.cpp
    const V3 back = normal(camera.eye - camera.at), right = normal(cross({0, 1, 0}, back)),
             up = cross(back, right);
```

All squares use the same image, and the player must not see this. Thus the example turns each square around `back` by a different angle:

```cpp examples/scenes/cave.cpp
        const V3 a = right * std::cos(turn) + up * std::sin(turn),
                 b = up * std::cos(turn) - right * std::sin(turn);
```

The CPU calculates all corners in each step and puts them in one batch. The vertices use the layout `MovingVertex`, thus the middle picture of [Chapter 18](18-two-pictures.md) can move each square.

The blend sets the order of the squares, as this table shows.

| Particle | Blend | Order |
|---|---|---|
| Smoke, mist, dust | Source over | From the back to the front |
| Fire, sparks, magic | Add | Each order gives the same result |

*Table 31.2. A particle tests the depth but does not write it. If it writes the depth, its clear corners hide the particles behind it.*

## A small target for mist

Mist has no small details. Thus a small target is sufficient. The engine draws all squares into 64 × 128 texels. Then it draws this target over the screen one time:

```passes
squares    64x128    # 64 squares, source over.
result     240x400   # The target over the scene.
```

*Figure 31.4. The small target has 8,192 pixels. This is 8.5 % of the screen.*

The target starts as transparent black. A square has the color *c* and the opacity *a*. It changes the color *C* of the target and its coverage *A*:

```math
C \leftarrow c\,a + C\,(1-a) \qquad A \leftarrow a + A\,(1-a)
```

After the last square, *C* contains the coverage. Thus the last draw does not multiply the color again:

```math
\mathrm{screen} \leftarrow C + \mathrm{screen}\,(1 - A)
```

The PICA200 has different blend factors for color and for alpha. Thus one draw calculates *C* and *A*:

```cpp src/painter.cpp
    Surface fog = *e.surface;
    fog.pixel.blend = blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::One,
                                Factor::OneMinusSourceAlpha);
    fog.pixel.depth |= kWriteAlpha;
```

The full effect writes 217,757 pixels, which is 16 % of the direct method. The Wind Waker port uses it for the weather of an island of ice. The next table gives the result.

| | Direct | Small target |
|---|---:|---:|
| Mean GPU time of a picture | 19.15 ms | 14.62 ms |
| Time that 95 % of the pictures obey | 19.96 ms | 15.35 ms |
| New pictures in one second | 51.5 | 59.8 |

*Table 31.3. The same position in the game, measured on a New Nintendo 3DS.*

One function gives the memory for the squares, with four vertices for each square:

```cpp include/citrogx/mist.hpp
// Reserve four vertices relative to origin() per quad. Use 1 to kMostQuads quads.
// Other counts return null. Use source-over blending without depth.
// Batches of 48 or more quads can use a smaller target.
MovingVertex* mistQuads(const Surface* surface, unsigned count);
```

[Figure 31.5](img/cg-mist-small.jpg) shows the target and compares the two methods.

| The color *C* | The coverage *A* |
|---|---|
| ![Soft violet clouds with large pixels](img/cg-mist-target.jpg) | ![Soft white clouds on black with large pixels](img/cg-mist-cover.jpg) |
| **The result** | **The difference from the direct method, × 8** |
| ![The cave with violet mist, equal to the direct method](img/cg-mist-small.jpg) | ![An almost flat gray picture](img/cg-mist-change.jpg) |

*Figure 31.5. The mean difference is 0.8 of 255 levels. The largest is 10.*

The method has three limits:

- **Depth.** The small target has no depth buffer. Thus the mist covers all objects, and also the objects in front of it. If a square tests the depth, the GPU reads the depth of a different position. [Figure 31.6](img/cg-mist-tiles.jpg) shows this fault.
- **View.** The target fits the full screen. For a smaller view, the engine draws the squares directly.
- **Number.** The last draw always costs 96,000 pixels. Thus the engine uses the target only from 48 squares.

| Without a depth test | With a depth test |
|---|---|
| ![A robot near a fire behind soft mist](img/cg-mist-part.jpg) | ![The same view. The mist has tall blocks with hard edges](img/cg-mist-tiles.jpg) |

*Figure 31.6. The blocks are parts of the depth buffer of the screen.*

## A shaft of light in the small levels

Shafts of light go through the windows of Twilight Princess. The image of a shaft has four levels, and two of them are fully transparent. [Figure 31.7](img/shaft-levels.svg) shows their opacities, from 0 to 255.

| The levels of the image | One level for each pixel | Two levels, mixed |
|---|---|---|
| ![Four squares: 0, 120, 121 and 0](img/shaft-levels.svg) | ![A light band with a hard edge at its top and at its bottom](img/cg-shaft-one.jpg) | ![The same band with a soft start and a soft end](img/cg-shaft-two.jpg) |

*Figure 31.7. A shaft from a program for this book. Its top is far away, and its bottom is near.*

Near the camera, the GPU reads level 0, and the shaft is not there. At a middle distance, the GPU reads level 1 or 2, and the shaft appears. Far away, it reads level 3. Thus the levels of the image are the fade, and the game does no calculation for it.

The port reads one level for each pixel, because this is faster. With this rule, the shaft starts at a hard edge. For these images only, the unit reads two levels and mixes them. [Figure 31.8](img/tp-shaft-after.jpg) shows a scene of the game.

| Before | After |
|---|---|
| ![A green ball of light. A ray at the upper right has a hard end](img/tp-shaft-before.jpg) | ![The same ball. The ray at the upper right is soft](img/tp-shaft-after.jpg) |

*Figure 31.8. A small fault: 95.4 % of the pixels agreed with the reference before the change, and 96.8 % after it.*

## Small levels of a soft image

A program makes the small levels from the full image. The material sets the rule, as this table shows.

| Material | What each level keeps |
|---|---|
| Cutout, with an alpha test | The part of the texels that passes the test |
| Blended | The light, thus the mean of four texels |
| Added light with thin lines | Nothing. The unit reads only level 0 ([Chapter 29](29-water.md)) |

*Table 31.4. With an incorrect rule, a small object changes its light or goes away.*

The port first used the rule for cutouts on all images. This rule changed the opacity of a soft image to almost 0. Thus the statues in [Figure 31.9](img/tp-discs-after.jpg) had no discs above their heads.

| Before | After |
|---|---|
| ![White statues in a row](img/tp-discs-before.jpg) | ![The same statues with a white disc above each head](img/tp-discs-after.jpg) |

*Figure 31.9. 43.7 % of the pixels agreed with the reference before the change, and 97.2 % after it.*

## Faults

The last table lists the faults of this chapter.

| Fault | Cause | Correction |
|---|---|---|
| Smoke is thin when the camera turns | The corners use directions of the world | Use the directions of the camera |
| The mist has blocks | A depth test in the small target | Draw without a depth test |
| The mist has dark edges | The last draw multiplies by the coverage again | Use the factor `One` for the color |
| A shaft has a hard end | One level for each pixel | Read two levels and mix them |
| A soft object goes away when it is small | The rule for cutouts | Keep the mean of the light |

*Table 31.5. The first cause is in the CPU code. The others are in the state of the GPU or in the images.*

<!-- navigation -->

---

[← Refraction](30-refraction.md) · [Contents](README.md) · [The interface →](32-interface.md)
