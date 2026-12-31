# A stronger sun

![Three pictures of an island in a stack: color, alpha and light](img/open-35.svg)

**The Wind Waker port has a second look for the New Nintendo 3DS: the HD mode. The models and the images stay the same. The light, the shadows and the effects change.**

The renderer of this mode is an optional part of the engine, with the name `CitroGX::HD`. [Choose a renderer](../techniques.md#select-the-wind-waker-renderer) shows how to start it. This chapter explains what it does.

[Figure 35.1](img/ww-pier-usual.jpg) compares the two looks on the console.

| Pier | Harbor | Stairs |
|---|---|---|
| ![Link on a pier in front of a dark blue sea](img/ww-pier-usual.jpg) | ![Link on brown planks, with a weak shadow](img/ww-harbor-usual.jpg) | ![Link in front of dark stone stairs](img/ww-stairs-usual.jpg) |
| **Pier, HD mode** | **Harbor, HD mode** | **Stairs, HD mode** |
| ![The same pier with a light sea and white shoes](img/ww-pier-hd.jpg) | ![The planks are light, and the shadow is dark and clear](img/ww-harbor-hd.jpg) | ![The walls are light green, and the ground is almost white](img/ww-stairs-hd.jpg) |

*Figure 35.1. Captures of a New Nintendo 3DS.*

The Wii U version of the game is the reference for this look: 377 pictures, one for each room. The port reads the color tables of that version from the disc of the player. This table shows the parts of the mode.

| Part | Usual look | HD mode | Chapter |
|---|---|---|---|
| Sun | Strength 1 | Strength up to 2 | [26](26-bloom.md) |
| Shadows | Outlines of the figures | Three maps with distances | [25](25-shadows.md) |
| Corners | — | Shade from the depth | [27](27-occlusion.md) |
| Bright areas | — | Bloom | [26](26-bloom.md) |
| Fog | The share of the game | This share to the power of 1.5 | [21](21-fog.md) |
| Sky and clouds | The color of the table | The light of the air added | — |

*Table 35.1. No part changes a model or an image.*

## A strength above 1

The screen has 8 bits for each channel. Thus a wall in the sun cannot be brighter than 255. But the sun of this mode has a strength up to 2. The part above 1 is the gain.

The alpha of the screen is free, because the opaque draws do not use it. Each material writes the gain there, multiplied by the ramp of its light. One draw at the end multiplies the screen by 1 + alpha. [Figure 35.2](img/cg-strong-usual.jpg) shows this with a scene of CitroGX.

| 1. Usual look | 2. Alpha: ramp × gain |
|---|---|
| ![An island with a lighthouse in soft light](img/cg-strong-usual.jpg) | ![The sides in the sun are gray. The sea, the sky and the shadows are black](img/cg-strong-alpha.jpg) |
| **3. Screen × (1 + alpha)** | **4. With corners and bloom** |
| ![The same island. The sand and the house are almost white](img/cg-strong-light.jpg) | ![The same view with soft dark borders and soft light](img/cg-strong-all.jpg) |

*Figure 35.2. The gain is 0.42. The sea and the sky have their own colors, thus their alpha is 0.*

The next stages make a usual material. The fog also covers a part of the gain.

```stages
RGB = mix(Shade, Sun, ramp)     A = ramp × gain
RGB = before × image            A = before
RGB = mix(fog, before, share)   A = before × share
```

*Figure 35.3. The light above white goes through all stages in the alpha.*

Wood, plants and nets have holes, and they use the alpha for the alpha test. Thus these materials put the gain into the color:

```stages
RGB = mix(Shade / 2, Sun × (1 + gain) / 2, ramp)
RGB = 2 × before × image        A = image alpha
RGB = mix(fog, before, share)   A = before
```

*Figure 35.4. A stage holds only 0 to 1. Thus stage 0 makes half of the light, and stage 1 multiplies by 2.*

The two materials give the same color. But the second one stops at 255, and the bloom gets no light above white from it.

## A shadow removes the gain

The gain is light from the sun, thus it must not stay in a shadow. In the port, one stage changes the color and the alpha with the light of the map:

```stages
RGB = mix(Air, before, light)   A = before × light
```

*Figure 35.5. The light is 0 in the shadow and 1 in the sun.*

The color `Air` is not black. It is the light that comes from the sky, and the tables have one color for each time of the day.

In CitroGX, marks and outlines make a shadow with one more draw on the ground. This draw multiplies the color by the shade and the alpha by 0:

```cpp examples/scenes/island.cpp
gx::Surface paint_ =
    marked(surface(shade, pixels(Multiplied, Multiplied, NoDepth)), gx::Marks::Where);
put(paint_.colors.color[0], rgb(kShadow), 0); // No light above white in the shadow.
```

The first `Multiplied` is for the color, and the second one is for the alpha.

## Six times of one day

The game has color tables for the times of the day, and it mixes two of them. The HD mode keeps this program and uses other tables. [Figure 35.6](img/ww-hour-1.jpg) shows the result.

| Before the sun | Dawn | Morning |
|---|---|---|
| ![A dark blue sea and sky](img/ww-hour-1.jpg) | ![A gray sea and a pink sky](img/ww-hour-2.jpg) | ![A light sea and a light sky](img/ww-hour-3.jpg) |
| **Noon** | **Evening** | **Night** |
| ![The same light, with the sun above](img/ww-hour-4.jpg) | ![An orange sky and a brown sea](img/ww-hour-5.jpg) | ![A dark blue sea and sky again](img/ww-hour-6.jpg) |

*Figure 35.6. The harbor of Windfall Island in HD mode.*

The shadows follow the sun. But near the horizon a shadow has no end, and the ground puts a shadow on itself. Thus the sun of the shadows never goes below 27 degrees.

## The cost

The next figure compares the longest GPU times of the two looks.

```bars ms | Usual look | HD mode
Outset Island       5.2   8.2
Windfall Island     6.0   8.9
House of Link       5.5   7.0
Forsaken Fortress   7.6   16.2
Forest Haven        11.2  16.1
Room of Ganon       11.6  13.4
limit  16.7  # 60 pictures each second
```

*Figure 35.7. Measurements on a New Nintendo 3DS.*

The near map stays until the sun turns by 0.3 degrees. At the fortress, the sun turns in each step, thus the port must draw the full map again. Almost no reserve stays.

## Faults

The deck of the ship was the most difficult surface. It is one mesh, and its image has holes for the ropes. [Figure 35.8](img/ww-deck-usual.jpg) shows it.

| Usual look | HD mode |
|---|---|
| ![Link on a brown deck](img/ww-deck-usual.jpg) | ![The deck is light. The ropes and Link put shadows on it](img/ww-deck-hd.jpg) |

*Figure 35.8. The deck uses three images, and the map of the sun is one more.*

The next table gives its correction and four more faults.

| Fault | Cause | Correction |
|---|---|---|
| A deck without sun | Its material uses all texture units | Put the fog into the vertex alpha |
| Green hair | Link put a shadow on himself, in large texels | Add a second map near the player |
| Black foam at the beach | One constant was black for the full model | Change only the materials that use it for light |
| Houses that are too bright | The shadow came after the ambient light | Send only the light of the sun through the map |
| Red and cyan areas | A field of a surface had no value | Give each field a value at the start |

*Table 35.2. Some of these faults occurred only during play.*

<!-- navigation -->

---

[← Drawn and seen](34-drawn-and-seen.md) · [Contents](README.md) · [Faults and their causes →](36-failures.md)
