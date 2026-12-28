# Bloom

![A frame with a bright window, its bright part, a blurred copy and the sum](img/open-26.svg)

**Bright pixels give light to the pixels around them. The PICA200 has no filter for this. A series of small draws makes it in one millisecond.**

An eye and a lens scatter light. Thus a bright window has a soft border, and this border tells you that the window is bright. A screen stops at 255, thus a picture cannot make the window brighter. Bloom draws the light around the window, as [Figure 26.1](img/tp-bloom-with.jpg) shows.

| Without bloom | Light that the pass adds, × 3 | With bloom |
|---|---|---|
| ![A wolf with a rider in front of a stone gate. The picture is blue and cold](img/tp-bloom-scene.jpg) | ![Yellow light on the sky, the stones and the back of the wolf](img/tp-bloom-added.jpg) | ![The same gate. The sky glows and the stones are warm](img/tp-bloom-with.jpg) |

*Figure 26.1. The gate of the castle in Twilight Princess, without its lines of text and its map.*

## The bright part

The first draw reads the screen and writes a target of 64 × 128 pixels. It keeps only the light above a threshold *T*. [Figure 26.2](img/tp-bright-3.jpg) shows this draw in the scene Dusk.

| The small picture | Brightness *Y* | Above the threshold | × color × gain |
|---|---|---|---|
| ![A man with a sword on his back, in large pixels](img/tp-bright-0.jpg) | ![The same picture in gray](img/tp-bright-2.jpg) | ![Almost black, with gray pixels on the sky and on the clothes](img/tp-bright-3.jpg) | ![The same pixels, brighter and in color](img/tp-bright-5.jpg) |

*Figure 26.2. The sky between the leaves and the clothes in the sun pass the threshold.*

The material has five stages:

```stages
RGB = mix(R, G, 1/2)       # Mean of red and green.
RGB = mix(B, before, 1/2)  # Brightness.
RGB = before − C0          # Threshold: 100 of 255.
RGB = scene × before       # Color of the pixel.
RGB = 4 × before × C1      # Gain: 3.
```

*Figure 26.3. The bright pass of the port. Each stage reads the result of the stage before it.*

A combiner cannot give a result below zero. Thus the subtraction in stage 2 removes all pixels below the threshold, and no test is necessary.

## The blur

The light must go far from its pixel. One direct blur of that width reads more than 100 pixels in each direction, but a draw can read three. Two properties of a blur make it possible:

1. A wide blur removes all detail. Thus a small target can hold the result.
2. The linear filter makes the small target large again without steps.

[Figure 26.4](img/tp-blur-3.jpg) shows the targets of the port. Each blur reads three positions on a circle, and its target has half the width of the target before it.

| Bright part, 64 × 128 | Blur 1, 32 × 64 | Blur 2, 16 × 32 | Blur 3, 8 × 16 |
|---|---|---|---|
| ![The gate with its bright sky and the bright parts of the stones](img/tp-blur-0.jpg) | ![The same picture, softer](img/tp-blur-1.jpg) | ![Large soft areas of light](img/tp-blur-2.jpg) | ![Large squares in white, blue and brown](img/tp-blur-3.jpg) |

*Figure 26.4. The last target has 128 pixels. The screen has 96,000.*

The port adds blur 1 and half of blur 3. Thus the light has a bright center and a wide border. The next table compares this version with the first one, which made only one blur.

| Pass | First version | New version |
|---|---:|---:|
| Copy of the picture | 0.71 ms | — |
| Bright part | 0.92 ms | 0.17 ms |
| Blurs | 0.10 ms | 0.22 ms |
| Sum of two blurs | — | 0.06 ms |
| Light on the screen | 0.54 ms | 0.49 ms |
| **All** | **2.27 ms** | **0.94 ms** |

*Table 26.1. The passes of two frames on a New Nintendo 3DS.*

The new version does more work in less time for three causes:

- The bright pass reads the screen directly. No copy is necessary, as [Chapter 9](09-copies.md) shows.
- The screen is in VRAM. The first version read its copy from the slower linear memory.
- The last draw adds red, green and blue into its alpha. Then the alpha test removes each pixel that gets no light. In this frame, 38,388 of 96,000 pixels stay.

## The color of the light

The last draw multiplies the light by a color and adds it to the screen. The game has two formulas for the sum:

```math
soft = light \times (1 - screen) + screen \qquad clear = light + k \times screen
```

The first formula adds less light to a bright pixel. Thus the result never stops at white, and a bright area keeps its colors. The second one can make the scene darker with *k* before it adds the light.

The game selects the threshold, the width, the color and the formula for each location and each time of the day. [Figure 26.5](img/tp-glow-twilight.jpg) shows one frame with the settings of five locations.

| The scene without bloom | Evening | Night |
|---|---|---|
| ![The gate in cold blue tones](img/tp-bloom-scene.jpg) | ![The gate with an orange sky](img/tp-glow-evening.jpg) | ![The gate with a green light on the stones](img/tp-glow-night.jpg) |
| **Twilight** | **Senses of the wolf** | **Palace of Twilight** |
| ![The gate in yellow light with soft borders](img/tp-glow-twilight.jpg) | ![The gate in a strong blue light](img/tp-glow-senses.jpg) | ![The gate in a green and blue light](img/tp-glow-palace.jpg) |

*Figure 26.5. The textures and the lamps are the same in all pictures. A program calculated the light with the passes of the GameCube version.*

This table gives the settings.

| Setting | Threshold | Color of the light | *k* | Formula |
|---|---:|---|---:|---|
| Evening | 100 | 255, 96, 0 | 1 | Soft |
| Night | 64 | 88, 165, 140 | 1 | Soft |
| Twilight | 40 | 207, 177, 56 | 0.82 | Clear |
| Senses of the wolf | 0 | 96, 186, 236 | 1 | Clear |
| Palace of Twilight | 48 | 60, 183, 160 | 1 | Soft |

*Table 26.2. Bloom is a tool for color in this game. One line of numbers changes the time of the day.*

In the Twilight, one more draw comes before the bloom. It makes a gray picture from the red channel and mixes 38 % of it into the scene. This gives the pale colors of that world.

## Light above white

A lamp and a white wall can have the same value: 255. The bright pass cannot find the lamp. The Wind Waker port has a solution: the alpha of the screen holds the light above white. CitroGX uses the same method.

```math
light = RGB \times (1 + A)
```

[Figure 26.6](img/cg-lamp-alpha.jpg) shows the lighthouse of the example. Only the glass of the lamp has alpha.

| Scene | Alpha | Light above white | With bloom |
|---|---|---|---|
| ![A lighthouse at night with an orange lamp and the moon](img/cg-lamp-plain.jpg) | ![A black picture with the white glass of the lamp](img/cg-lamp-alpha.jpg) | ![The same lighthouse. The lamp is white and yellow](img/cg-lamp-light.jpg) | ![The lamp with a wide soft light around it](img/cg-lamp-with.jpg) |
| **Bright part** | **Round 1** | **Round 2** | **Round 3** |
| ![The lamp, a part of the moon and of the beam](img/cg-lamp-bright.jpg) | ![The same areas with soft borders](img/cg-lamp-1.jpg) | ![Wider soft areas](img/cg-lamp-2.jpg) | ![One large soft light](img/cg-lamp-3.jpg) |

*Figure 26.6. The bloom of the engine.*

The next table follows three pixels through the passes.

| Step | Lamp | Gallery below the lamp | Sky, 60 pixels away |
|---|---:|---:|---:|
| Scene | 255, 196, 106 | 12, 10, 65 | 28, 24, 78 |
| Alpha | 255 | 0 | 0 |
| Bright part | 255, 255, 212 | 0, 0, 0 | 0, 0, 0 |
| Round 1 | 127, 122, 101 | 0, 0, 0 | 0, 0, 0 |
| Round 2 | 182, 179, 149 | 15, 15, 12 | 0, 0, 0 |
| Round 3 | 118, 117, 100 | 57, 56, 49 | 13, 12, 12 |
| Scene × (1 + alpha) | 255, 255, 212 | 12, 10, 65 | 28, 24, 78 |
| **With bloom** | **255, 255, 229** | **67, 65, 102** | **39, 35, 86** |

*Table 26.3. The light goes to the gallery in the second round and to the sky in the third.*

This is the bright pass:

```cpp src/post.cpp
constexpr native::Look kBright = look({
    {keep(Image0), timesAdd(Image0, Fixed, Fixed), kHalf},             // A = (1 + A) / 2
    {times(Before, alphaOf(Before)), keep(Before)},                    // RGB = light / 2
    {keep(Before), mix(redOf(Before), greenOf(Before), Fixed), kHalf}, // A = (R + G) / 2
    {keep(Before), fourfold(subtract(Before, Fixed)), C0},             // A = 4 * (A - C0)
    {doubled(times(Before, alphaOf(Before))), keep(Fixed), Full},      // RGB = light * A
});
```

A stage cannot hold a value above 1, but the light goes to 2. Thus stage 1 makes half of the light, and stage 4 multiplies by 2 again. The brightness comes from red and green, because these two channels give 90 % of the brightness that an eye sees.

## The passes of the engine

The function `post()` records nine draws at the end of the scene:

```passes
copy      128x256   # Reads the screen.
bright    64x128
blur 1    64x128    # Up and down, 1.33 texels.
blur 1    64x128    # Left and right.
blur 2    64x128    # 3.2 texels.
blur 2    64x128
blur 3    64x128    # 6.5 texels.
blur 3    64x128
```

*Figure 26.7. The targets of the engine at one scale. The ninth draw adds the light to the screen.*

Each blur pass reads three samples. A sample between two texels gives their mean, thus three samples read five texels.

```cpp src/post.cpp
for (const float texels : {1.3333f, 3.2f, 6.5f}) {
    for (const bool vertical : {false, true}) {
        const Blur blur(fixed_.glow[1 + vertical], kUnit, vertical, texels, 76, 90);
        into(device::glow(2 - vertical));
        fill(blur.surface);
    }
}
```

The next table gives the width of the blur. The deviation is the distance that holds 68 % of the light.

| Round | Distance of the samples | Deviation | Samples for each pixel |
|---|---:|---:|---:|
| 1 | 1.33 texels | 1.2 texels | 6 |
| 2 | 3.2 texels | 2.7 texels | 6 |
| 3 | 6.5 texels | 5.5 texels | 6 |
| All | — | 6.2 texels | 18 |

*Table 26.4. One texel covers 3.75 pixels of the screen. Thus the deviation is 23 pixels.*

The distance grows by a factor of 2 to 2.4 in each round. With a larger factor, gaps between the samples show as rings.

The nine draws write 186,112 pixels. The formula of [Chapter 10](10-cost.md) gives 1.0 ms. Light above white adds one draw on the full screen: 0.5 ms.

```cpp
gx::post({.glow = 0.7f, .threshold = 0.8f, .light = true});
```

> [!CAUTION]
> Draw the interface after `post()`. The pass reads the screen, thus it also spreads the light of white text.

## Faults

[Figure 26.8](img/tp-glow-hall-after.jpg) shows two frames of the console before and after the new version of the pass.[^1]

[^1]: The reference is the same moment in the version for the Mac. A pixel agrees if no channel is different by more than 16 levels.

| One blur | Three blurs |
|---|---|
| ![Dark beams before bright windows. The borders are sharp](img/tp-glow-hall-before.jpg) | ![The same beams. The light of the windows covers their borders](img/tp-glow-hall-after.jpg) |
| **One blur** | **Three blurs** |
| ![Link and Midna in the clouds with sharp outlines](img/tp-glow-friends-before.jpg) | ![The bright sky covers the outlines of Link and Midna](img/tp-glow-friends-after.jpg) |

*Figure 26.8. Twilight Princess on a New Nintendo 3DS. In the first scene, 60 % of the pixels agreed with the reference before the change, and 94 % after it.*

This table gives the faults of bloom in the two ports.

| Fault | Cause | Correction |
|---|---|---|
| A lamp gives only a small light | The gain comes before the blur and stops at 255 | Put the gain into the weights of the blur |
| Weak light disappears in the blur | The filter removes the fraction below 1/255 in each pass | Set the threshold 2 levels lower |
| Mist gets a glow | The mist was in the picture before the bright pass | Draw the mist after the bright pass |
| The blue sea gives light | The threshold compared each channel alone | Use one brightness for the pixel |
| Incorrect colors, only on the console | A target of the format RGB8 | Use RGBA8 for each target |
| Light at the edge of the screen | The pass read memory after the last pixel | Read only the centers of the texels |

*Table 26.5. Faults of bloom and their corrections.*

<!-- navigation -->

---

[← Shadows](25-shadows.md) · [Contents](README.md) · [Occlusion →](27-occlusion.md)
