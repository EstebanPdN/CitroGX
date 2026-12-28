# Combiners

![Six lozenges in a row, with lines between them](img/open-07.svg)

**A combiner stage gets three colors, does one operation and gives one color. Six stages in a row are the only program that a pixel gets.**

A modern GPU runs a program with loops and thousands of operations for each pixel. The PICA200 has six fixed steps. For each step, a register selects the inputs, the operation and the scale. These six steps are sufficient for each effect in Part III.

## One stage

Each stage has two halves that operate at the same time. One half makes red, green and blue. The other half makes alpha. The first table gives the inputs of a stage, and the second table gives its operations.

| Input | Name in the engine |
|---|---|
| Color of the vertex program | `Raster` |
| Textures 0, 1 and 2 | `Image0`, `Image1`, `Image2` |
| Constant of the stage | `Fixed` |
| Result of the stage before it | `Before` |
| Buffer | `Kept` |

*Table 7.1. The inputs. An input can give its color, its alpha, or one of its channels in all three positions. A stage can also invert each of these: 255 minus the value.*

| Operation | Result | Name in the engine |
|---|---|---|
| Replace | a | `keep(a)` |
| Modulate | a · b | `times(a, b)` |
| Add | a + b | `add(a, b)` |
| Add signed | a + b − 128 | `addSigned(a, b)` |
| Subtract | a − b | `subtract(a, b)` |
| Interpolate | a + (b − a) · c | `mix(a, b, c)` |
| Multiply, then add | a · b + c | `timesAdd(a, b, c)` |
| Add, then multiply | (a + b) · c | `addTimes(a, b, c)` |

*Table 7.2. The operations of the engine. The result stays between 0 and 255. Then the stage multiplies it by 1, 2 or 4 and limits it again.*

There is no division, no comparison and no square root. There are also no negative numbers. Part III shows how each effect gets these results in a different manner.

## One pixel of an arm

This is the material of the arm of Link in [Figure 1.1](img/tp-woods-large.jpg). It has one texture, one vertex color and fog. The next figures show the pictures and the stages.

| Texture | Light | Texture × light | × 4 | With fog |
|---|---|---|---|---|
| ![The arm with its texture only](img/tp-link-texture.jpg) | ![The arm with its light only, dark](img/tp-link-light.jpg) | ![The product, almost black](img/tp-link-product.jpg) | ![The product at full brightness](img/tp-link-gain.jpg) | ![The arm with fog](img/tp-link-result.jpg) |

*Figure 7.1. The same draws at each stage. The chip calculates all five values for each pixel, and it keeps only the last one.*

```stages
RGB = texture × light     # The color of the skin in this light.
RGB = before × 4          # The game stored the light at one quarter.
RGB = mix(before, fog, amount)   # Far pixels get the color of the air.
```

*Figure 7.2. The three stages of the material.*

The table gives the numbers of one pixel. You can calculate them with a pencil.

| Step | Red | Green | Blue |
|---|---:|---:|---:|
| Texture | 127 | 102 | 86 |
| Light | 63 | 45 | 43 |
| Stage 0: texture × light / 255 | 31 | 18 | 15 |
| Stage 1: × 4 | 124 | 72 | 60 |
| Fog color | 75 | 80 | 85 |
| Stage 2: 19 / 255 of the fog | 120 | 73 | 62 |

*Table 7.3. One pixel of the arm. The list, the texture and the constants come from the memory of a console. The software PICA200 calculated the steps.*

## Light above white

The game stores the light at one quarter of its value. The cause is the limit of a color. A vertex color has 8 bits and stops at 255. A sun and a lamp together can give more than this. The game divides all light by four and multiplies at the end. Thus a light can be four times brighter than the texture.

The price is precision. After the multiplication, only 0, 4, 8, 12 and so on are possible. A dark wall with a smooth light shows these steps as bands. Fog hides them, because its stage comes after the multiplication and mixes new values into the color.

Use the scale 2 if your light stays below two times white. Use the scale 1 for a surface that is always dark.

## Six stages

The hair of Midna uses all six stages. It has no light from the scene. Two textures give the shape, and three constants give the colors. The next figure shows the result after each stage.

| 0 | 1 | 2 | 3 | 4 | 5 |
|---|---|---|---|---|---|
| ![Gray strands](img/tp-hair-0.jpg) | ![Gray strands with a bright area](img/tp-hair-1.jpg) | ![Dark green strands](img/tp-hair-2.jpg) | ![Red and orange strands](img/tp-hair-3.jpg) | ![Orange strands with bright tips](img/tp-hair-4.jpg) | ![The hair in the picture](img/tp-hair-result.jpg) |

```stages
RGB = image 0                     # Gray strands.
RGB = before × image 1 × 4        # A bright area that moves with the camera.
RGB = before × (100, 135, 0)      # A dark green: the slope of the gradient.
RGB = before + (80, 0, 0)         # Red: the start of the gradient.
RGB = image 2 × (0, 195, 195) + before   # Bright tips.
RGB = mix(before, fog, amount)    # Fog.
```

*Figure 7.3. The hair of Midna, stage by stage.*

Stages 2 and 3 are a method for many materials. A gray value g becomes a color on a line between two colors: g · slope + start. Dark gray gives red, and light gray gives orange. One gray texture can make fire, gold, grass or ice. Only two constants change.

## The buffer

The first stages frequently make a value for a later stage, such as a shadow. But a stage reads only the result of the stage before it. For this, the chip has a **buffer**. Each of the stages 0 to 3 can write its result to the buffer, and a later stage can read it. The ground in the woods uses it:

```stages
RGB = shadow of leaves + 45     # Goes to the buffer.
RGB = ground texture × light
RGB = before × buffer           # The light gets to the ground between the leaves.
RGB = before × 4
RGB = mix(before, fog, amount)
```

*Figure 7.4. The ground in the woods. Stage 0 makes a shadow that does not become black, and stage 2 uses it.*

The buffer has a delay of one stage. Stage 1 cannot read what stage 0 wrote, because the write occurs at the end of stage 1. Put one other stage between them, as in the figure.

> [!NOTE]
> The register of the buffer has one bit for each stage from 0 to 3. One group is for the color and one is for alpha. In the engine, these are the lower and the upper half of `bufferUpdate`.

## How the chip rounds

A stage calculates with integers from 0 to 255. The rules in this table come from full frames of a New Nintendo 3DS. With them, the software PICA200 gives the same bytes as the chip.

| Operation | Rule |
|---|---|
| a · b | Nearest integer of a · b / 255 |
| a · b + c | The product goes to the nearest integer. Then the sum. Then the limit at 255 |
| Interpolate, a color that increases | Nearest integer |
| Interpolate, a color that decreases | Always down |
| × 2, × 4 | After the round. The result has steps of 2 or 4 |

*Table 7.4. The arithmetic of a stage.*

You can see the fourth rule in the hair. Its fog amount is only 1 / 255. Red goes from 122 to a fog of 182 and does not change. Green goes from 159 to a fog of 120, and one part of 255 is sufficient to make it 158. If a program mixes a layer again and again with a small amount, the layer becomes darker.

> [!CAUTION]
> After stage 0, do not add three inputs if all of them are `Raster` or images. The chip reads only two. In 1,613 of 1,620 test squares on a New Nintendo 3DS, it used the stage before, and not the third input. `hand::look()` does not accept such a stage.

## In code

A material in the engine is a list of stages, and the compiler does a check of each one. An error in a stage stops the build and not the console. This is the skin of the figure in two stages:

```cpp
using namespace citrogx::hand;

constexpr auto skin = fogged(look({
    // Texture × light × 4
    {fourfold(times(Image0, Raster)), keep(Fixed), Full},
}));
```

The scale moved to stage 0. The chip rounds before it multiplies, thus the picture is the same. The function `fogged()` adds a fog curve in a free texture unit and the stage that mixes it. [Chapter 14](14-materials.md) gives all functions, and [Appendix B](b-combiner.md) gives the bits of each register.

<!-- navigation -->

---

[← Textures](06-textures.md) · [Contents](README.md) · [Tests and blending →](08-tests.md)
