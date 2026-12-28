# Materials

![Stacked planes. Texture, constant, light and fog come in from the sides. A red triangle is on top](img/open-14.svg)

**A material makes the color of a pixel from images, light and constants. This chapter puts six materials on one model.**

## Three records

The engine divides a material into three records, as [Figure 14.1](img/look-surface.svg) shows.

![Three boxes from left to right: look, surface, pixel state](img/look-surface.svg)

*Figure 14.1. The look holds the calculation. The surface holds the data. The pixel state holds the tests.*

- **The look** is a constant of the program. The compiler makes it and examines it.
- **The surface** belongs to one object. It holds the address of the look, the images, the colors, the lights and the fog.
- **The pixel state** is a part of the surface. It selects the tests and the blend of [Chapter 8](08-tests.md).

Many surfaces can use one look. All stones of a level have the same look, and each stone has its own image.

## Six robots

The example `materials` draws one robot six times. The model does not change. Only the material changes. The first three robots use an image and a light, as [Figure 14.2](img/cg-robot-soft.jpg) shows.

| Image | Light | Image × light |
|---|---|---|
| ![A light blue robot with orange rings and flat colors](img/cg-robot-image.jpg) | ![The same robot in white and gray](img/cg-robot-light.jpg) | ![The robot with its colors and with soft shades](img/cg-robot-soft.jpg) |

*Figure 14.2. One stage for each robot. The image gives the color, and the light gives the shape.*

The other three use a value of the vertex as a texture coordinate. [Figure 14.3](img/cg-robot-steps.jpg) shows them.

| Steps | Metal | Ghost |
|---|---|---|
| ![The robot with a hard line between a light side and a violet side](img/cg-robot-steps.jpg) | ![The robot reflects a violet sky and a brown floor](img/cg-robot-metal.jpg) | ![A blue robot with dark horizontal lines](img/cg-robot-ghost.jpg) |

*Figure 14.3. Two stages for each robot. The light, the normal and the height select the texel.*

The same methods make the figures of a game. [Figure 14.4](img/tp-wolf-result.jpg) shows Midna on the wolf in Twilight Princess.

| Image | Light | Image × light × 4 | Result |
|---|---|---|---|
| ![Midna on the wolf with texture colors only. Her hair is gray](img/tp-wolf-image.jpg) | ![The two figures in blue-gray light. The hair is black](img/tp-wolf-light.jpg) | ![The two figures in dark blue tones with gray hair](img/tp-wolf-product.jpg) | ![The two figures. The hair is orange and the lines on the skin are cyan](img/tp-wolf-result.jpg) |

*Figure 14.4. Two figures with 76 draws. Most of them use one image and one light.*

The hair and the lines on the skin have their own light, thus they are bright in a dark area. Constants of the material make their color. The hair is black in the second picture, because its vertex color does not hold a light. It holds the quantity of fog. [Chapter 7](07-combiners.md) shows its six stages.

## Write a look

The function `look()` gets a list of stages. This is the look of the third robot:

```cpp examples/materials/main.cpp
constexpr native::Look kSoft = look({{times(Image0, Raster), keep(Fixed), Full}});
```

A stage has three parts:

1. **The operation for the color.** Here it multiplies the first image by the color of the vertex program.
2. **The operation for alpha.** Here it keeps the constant.
3. **The constant.** `Full` is 255 in the four channels.

[Chapter 7](07-combiners.md) gives the inputs and the operations. The next table gives the functions that change one input or one result.

| Function | Result |
|---|---|
| `inverse(a)` | 255 − a |
| `alphaOf(a)` | The alpha of a in all channels |
| `redOf(a)`, `greenOf(a)`, `blueOf(a)` | One channel of a in all channels |
| `doubled(operation)` | The result × 2 |
| `fourfold(operation)` | The result × 4 |

*Table 14.1. Functions for the inputs and the scale of a stage.*

A texture has four channels. `redOf()` and its relatives let one texture hold four gray pictures. [Chapter 25](25-shadows.md) uses this for shadows, and [Chapter 29](29-water.md) uses it for water.

## Constants

A look does not hold colors. It holds the names of colors, and the surface gives their values. Thus one look can make a red robot and a green robot. The next table gives the names.

| Name | Value in the surface | Use it for |
|---|---|---|
| `C0`, `C1`, `C2` | `colors.color[0]` to `[2]` | Colors of the material |
| `K0` to `K3` | `colors.konst[0]` to `[3]` | Colors that change with the time |
| `FogColor` | `colors.fog` | The color of the air |
| `Full`, `Nothing` | — | 255 and 0 |
| `all(P_Eighth + n)` | — | The gray value 32 · n |

*Table 14.2. The constants of a stage. The first two rows have the names of the GameCube registers.*

Each stage gets one constant. If a stage must have two, the vertex color can hold the second one. The function `raster()` puts a constant into it. This is the look of the fourth robot:

```cpp examples/materials/main.cpp
constexpr native::Look kSteps = [] {
    native::Look l = look({
        {mix(Raster, Fixed, redOf(Image0)), keep(Fixed), K0},
        {times(Before, Image1), keep(Before)},
    });
    l = from(l, 0, native::Generator::Light);
    return raster(l, C0, C0); // Put the constant C0 in the vertex color.
}();
```

The lambda has no cost on the console. The compiler does the work and keeps only the result of 252 bytes.

## The source of a coordinate

A texture coordinate usually comes from the vertex. The function `from()` selects a different source for one unit. This table gives the sources.

| Source | The coordinate is | Effect |
|---|---|---|
| `Texture0`, `Texture1`, `Texture2` | A coordinate pair of the vertex | Usual textures |
| `Position` | The position of the vertex | Lines, caustics, shadows from above |
| `Normal` | The direction of the surface | Metal, glass, a bright edge |
| `Light` | The red and green light of the vertex | Light in steps |
| `Fog` | The distance from the camera | Fog |
| `Screen` | The position on the screen | Hot air, water, reflections |

*Table 14.3. The sources of a texture coordinate.*

A matrix in the surface moves and scales the coordinate. The vertex program does this calculation. For a pixel, there is no difference between a usual texture and a reflection.

### Steps

The fourth robot has two tones and a hard edge. The GPU cannot compare a light with a limit in a stage. But a texture can hold the result of all comparisons. The light selects a texel in a **ramp**: a texture that is dark at the left and light at the right. The next figure shows the two stages.

```stages
RGB = mix(C0, K0, red of image 0)   # The ramp selects shade or light.
RGB = before × image 1              # The colors of the robot.
```

*Figure 14.5. The stages of the look `kSteps`. Image 0 is the ramp.*

The vertex color C0 is the shade, and the constant K0 is the light. [Chapter 22](22-toon-light.md) goes into the details of this method.

### Metal

The normal is a direction with three numbers from −1 to 1. The matrix moves the first two into the range of a texture:

```cpp examples/materials/main.cpp
static constexpr Matrix toImage{{{0.46f, 0, 0, 0.5f}, {0, 0.46f, 0, 0.5f}, {0, 0, 1, 0}}};
```

A surface that points up reads the top of the image. A surface that points to the left reads the left side. The image is a picture of a room: a bright sky, a dark floor and one lamp. The factor 0.46 keeps a small distance from the edge of the image.

The normal is in the space of the camera. Thus the reflection stays in position when the robot turns, as on a real ball of metal.

### Ghost

The sixth robot reads its height in the world. The bit `worldTextures` selects the space of the world for the unit, and the matrix makes 22 lines in one unit of height. Then the robot goes into the picture with an addition.

An addition has a problem with a closed model. Each layer adds its light, thus you see the arms through the body. The example draws the model two times to prevent this. The first draw writes only the depth:

```cpp examples/materials/main.cpp
if (kind == Ghost) { // Only the nearest side adds light. Write its depth first.
    static constexpr gx::Surface depth = surface(kNothing, kDepthOnly);
    robot.draw(&depth, pose), eye.draw(&depth, pose);
}
```

The second draw has a depth test with "nearer or the same". Only the nearest side of the robot has the same depth. Thus each pixel gets the light one time.

## The pixel state

The function `pixels()` gets a blend, a depth mode and a side to reject. The example uses three states, and the next table gives the states for a game.

```cpp examples/materials/main.cpp
constexpr native::PixelState kSolid = pixels(Opaque, DepthWritten, native::Cull::Back);
constexpr native::PixelState kGlass = pixels(Added, DepthTested, native::Cull::Back);
constexpr native::PixelState kDepthOnly = unseen(DepthWritten, native::Cull::Back);
```

| Object | Blend | Depth |
|---|---|---|
| Ground, wall, figure | `Opaque` | `DepthWritten` |
| Leaf with holes | `Opaque` and an alpha test | `DepthWritten` |
| Glass, smoke, water | `Over` | `DepthTested` |
| Fire, light, ghost | `Added` or `Lighter` | `DepthTested` |
| Shadow | `Multiplied` | `DepthTested` |
| Interface | `Over` | `NoDepth` |

*Table 14.4. A state for each type of object. Draw the objects in this sequence.*

Draw glass and smoke after all solid objects, and draw the farthest one first. The blend uses the color that is in the target at that time.

## The compiler does a check

A look is a `constexpr` value. If it does not obey a rule of the chip, the program does not compile. The error shows the rule:

```text
hand.hpp:143: error: call to non-'constexpr' function 'rejectLook'
  143 | rejectLook(l, "After stage 0, a stage reads at most two images or raster colors.");
```

This table gives the six rules.

| Rule | Cause |
|---|---|
| A look has six stages at most. | The chip has six. |
| Stage 0 cannot read the buffer. | The buffer has a delay of one stage. |
| A stage that goes to the buffer has two stages after it. | The same delay |
| After stage 0, a stage reads at most two images or raster colors. | A limit of the chip, not in the documents |
| Only unit 0 can divide. | The chip has one divider for textures. |
| Fog uses one free texture unit. | The fog curve is a texture. |

*Table 14.5. The rules of a look.*

## Find an error in a material

If a material is incorrect, look at its parts. Replace the look with one stage that shows one input, and look at the picture. This is the method of all layer pictures in this book.

1. Show each image: `look({{keep(Image0), keep(Fixed), Full}})`.
2. Show the light: `look({{keep(Raster), keep(Fixed), Full}})`.
3. Show the first stage alone, then the first two, and so on.
4. Show alpha as gray: `look({{keep(alphaOf(Image0)), keep(Fixed), Full}})`.

The first incorrect picture shows the stage with the error. The software PICA200 of [Chapter 20](20-software-pica.md) gives the inputs of each stage for one pixel.

<!-- navigation -->

---

[← A cube with depth](13-cube.md) · [Contents](README.md) · [The native format →](15-native-format.md)
