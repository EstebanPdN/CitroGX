# Fog

![A row of towers on a plane. Each tower is paler than the one before it](img/open-21.svg)

**Fog mixes the color of a surface with the color of the air. A far surface gets more air. The effect uses one image, one stage and nine instructions.**

## A picture with air

[Figure 21.1](img/tp-air-with.jpg) shows a frame of Twilight Princess without its fog, the quantity of fog, and the result. The face is near the camera and gets 1 % of the air color. The leaves in the center get 53 %.

| Without fog | Share of the air | With fog |
|---|---|---|
| ![A man with a sword in front of dark leaves. All parts have the same contrast](img/tp-air-without.jpg) | ![The same view in gray. The man is black and the far leaves are white](img/tp-air-share.jpg) | ![The man in front of pale leaves. The background is far away](img/tp-air-with.jpg) |

*Figure 21.1. Faron Woods at dusk. White is only air. The mean of the picture is 19 %.*

Fog does three jobs in a game:

- **It shows the distance.** Without fog, the leaves and the sword have the same contrast, and the picture is flat.
- **It hides the end of the world.** A surface with 100 % fog has the color of the sky. The game can stop its models there.
- **It gives the hour.** The color of the air changes from morning to night, and all surfaces change with it.

[Figure 21.2](img/air-colors.svg) shows the air of five frames. A dark color is also correct: the spring is below trees, and its air is almost black.

![Five tiles with the fog colors of five frames: dark gray, sand, orange, black and light gray](img/air-colors.svg)

*Figure 21.2. The fog color of five frames and its mean share of the picture.*

Use the color of the sky at the horizon. [Figure 21.3](img/cg-fog-other.jpg) shows the result with a different color: the end of the sea becomes a line.

| Air with the color of the horizon | Air with a different color |
|---|---|
| ![An island in pale pink air. The sea goes into the sky without a line](img/cg-fog-linear.jpg) | ![The same island. The far sea is a green band below a pink sky](img/cg-fog-other.jpg) |

*Figure 21.3. The same scene and the same quantity of fog.*

## The equation

The share of the fog goes from 0 at a start distance to 1 at an end distance. Then it mixes two colors:

```math
f = \mathrm{clamp}\left(\frac{d - \mathrm{start}}{\mathrm{end} - \mathrm{start}}\right) \qquad \mathrm{out} = \mathrm{mix}(\mathrm{surface},\ \mathrm{air},\ f)
```

The PICA200 has a fog unit. It reads the depth and finds the share in a table of 128 entries. The engine does not use it, for two causes:

- The table is one state for all draws. A game with a different fog for the sky, the sea and the figures must send the table again and again.
- The usual depth of [Chapter 8](08-tests.md) is not linear. With a near plane at 1 and a far plane at 100, all distances above 80 read the same entry.

The engine uses a texture as the table. The image has 256 × 8 texels, and the alpha of a column is its number. The vertex program calculates *f* and writes it as a coordinate. The GPU interpolates the distance with perspective, thus the share is accurate in each pixel, also on a large triangle.

The function `fogged()` adds the image and one stage to a look:

```cpp include/citrogx/hand.hpp
constexpr native::Look fogged(native::Look l) {
    for (unsigned unit = 0; unit < 3; ++unit) {
        if (l.unit[unit] != native::U_None) {
            continue;
        }
        l.unit[unit] = native::U_FogRamp;
        l.coordinate[unit] = {native::Generator::Fog, 0xFF, 0, 0};
        addStage(l,
                 {mix(Before, Fixed, alphaOf({std::uint8_t(3 + unit), 0, 0})), keep(Before), FogColor});
        return l;
    }
```

The surface gives the two distances and the color: `fogStart`, `fogEnd` and `colors.fog`. If the two distances are equal, there is no fog.

## Flat or round

The usual distance is the depth of the vertex in the direction of the view. It is flat: a tree at the side of the screen has less fog than a tree in the center at the same distance. When the camera turns, the tree goes into the fog or comes out of it. [Figure 21.4](img/fog-round.svg) shows this from above.

![Two views from above. The lines of equal fog are straight at the left and round at the right](img/fog-round.svg)

*Figure 21.4. Lines of equal fog. The camera is at the bottom.*

The round distance is the length of a line from the camera to the vertex. This uses a square root, and each vertex pays for it. The Twilight Princess port uses `distance × (1 + c·x²)`. This saves 20 instructions for each vertex.

The engine uses two straight lines. If `fogRound` is true, the vertex program selects the larger of two values:

```text
max(z * fog.x, z * fog.w + abs(x) * fog.z) + fog.y
```

At the side of the screen, the second value becomes larger. For a view of 60°, the result at the edge is 1.43 times the flat distance. The correct factor is 1.39.

## A different curve

The line from start to end is a selection, and not a law. In real air, the light decreases by the same factor in each meter. [Figure 21.5](img/fog-curves.svg) compares the line with two other curves, and [Figure 21.6](img/cg-fog-squared.jpg) shows them on one scene.

![A chart of fog and distance. The exponential curve rises first, the squared curve rises last](img/fog-curves.svg)

*Figure 21.5. Three curves between the same start and the same end.*

| Linear | Squared | Exponential |
|---|---|---|
| ![The lighthouse is half as strong as in clear air](img/cg-fog-linear.jpg) | ![The lighthouse is almost as strong as in clear air](img/cg-fog-squared.jpg) | ![The lighthouse is almost the color of the sky](img/cg-fog-exponential.jpg) |
| ![The lighthouse in middle gray](img/cg-fog-linear-share.jpg) | ![The lighthouse in dark gray](img/cg-fog-squared-share.jpg) | ![The lighthouse in light gray](img/cg-fog-exponential-share.jpg) |

*Figure 21.6. The lighthouse gets 45 %, 21 % and 78 % of the air color. The start and the end are the same.*

The squared curve keeps the near half of the scene clear. Wind Waker HD uses it.[^1] The exponential curve looks like thick mist.

The curve is in the image, thus a different curve has no cost. A game can use its own image with the source `Fog`:

```cpp
constexpr native::Look kOwnFog = from(look({
    {times(Image0, Raster), keep(Fixed), Full},
    {mix(Before, Image2, alphaOf(Image2)), keep(Before)},
}), 2, native::Generator::Fog);
```

This look also uses the color of the image. Thus the air can change its color with the distance: orange near the camera, and violet at the horizon.

[^1]: The port compared the two games and found the square in the picture. *HD look: Wind Waker HD's light and shadows, measured against HD*. bluewake, pull request 533, 2026.

## Fog for each blend

The fog stage in the last section is for a solid surface. A draw with a different blend must use a different stage. The next table gives them, with *f* for the share of the fog.

| Draw | Last stage | Cause |
|---|---|---|
| Solid, or glass over the picture | mix(color, air, *f*) | The surface gets the color of the air. |
| Light that adds | color × (1 − *f*) | The air removes light. The surface below has its own fog. |
| Shadow or water that multiplies | mix(color, white, *f*) | White changes nothing. |
| Sky | — | The sky is the color of the air. |
| Interface | — | It is not in the world. |

*Table 21.1. The fog stage for each blend.*

The stream in [Chapter 29](29-water.md) uses the third row. It multiplies the picture, and far water becomes white in its last stage. Thus there is no edge in the fog.

Do not use the first row for a draw that adds light. The pixel already has the color of the air, and a far flame adds it a second time. The fog then shows a bright spot.

## No free unit

Fog uses one of three texture units and one of six stages. Some materials use all of them. There are two solutions:

1. **Put the share in the vertex.** With the flag `LookFogInPrimary`, the vertex program writes *f* to the alpha of the vertex color. The hair in [Chapter 7](07-combiners.md) uses the red channel for its light. The program cuts negative values at the vertices, thus a large triangle across the start distance is not accurate.
2. **Put two images into one.** Two gray images can use two channels of one texture. Then one unit is free.

[Figure 21.7](img/tp-moss-after.jpg) shows a room where the Twilight Princess port had no unit for the fog of the ground. The earth in front is too red, because it does not get the green of the air. After the second solution, 98.0 % of the pixels agree with the reference. Before it, the value was 94.1 %.

| Ground without fog | Two images in one texture |
|---|---|
| ![A person in a dark cave. The ground in front is red](img/tp-moss-before.jpg) | ![The same cave. The ground has the green tone of the air](img/tp-moss-after.jpg) |

*Figure 21.7. One room on the console, before and after the correction.*

## Cost

The next table gives the full cost of the fog.

| Part | Cost |
|---|---|
| Vertex program | 9 instructions, flat or round |
| Texture units | 1 of 3 |
| Stages | 1 of 6 |
| Image | 4 KiB, one time for the full game |
| Time for each pixel | No effect in the measurements of [Chapter 10](10-cost.md) |

*Table 21.2. The cost of the fog.*

Fog can also save time. You cannot see a model that has only the color of the air. Compare its distance with `fogEnd`, and do not draw it.

<!-- navigation -->

---

[← The software PICA200](20-software-pica.md) · [Contents](README.md) · [Toon light →](22-toon-light.md)
