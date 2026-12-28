# The first triangle

![A red triangle on a grid. A marker shows each of its three corners](img/open-12.svg)

**This program draws one triangle with a color at each corner. It uses each part of the engine one time: a material, vertices, a draw and a step.**

[Figure 12.1](img/cg-triangle.jpg) shows the result. The source is `examples/triangle/main.cpp`. It has no model and no texture. The program calculates three corners in each step and gives them to the engine.

![A triangle on a dark screen. Its corners are red, green and blue, and the colors mix between them](img/cg-triangle.jpg)

*Figure 12.1. The triangle. The corners have one color each, and the GPU calculates all colors between them.*

## Start the engine

`gfxInit()` opens the connection to the LCD and the GPU. The engine uses this connection, thus this call must come first. The bottom screen shows text and does not use the engine.

```cpp examples/triangle/main.cpp
gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
consoleInit(GFX_BOTTOM, nullptr);
...
if (!gx::start()) {
```

`start()` allocates the memory of [Chapter 11](11-architecture.md), makes the vertex programs ready and starts the worker. It returns false if there is not sufficient memory.

> [!CAUTION]
> Do not use `gfxSwapBuffers()` or citro3d after `start()`. They control the top LCD and the GPU, and only the engine must control them until `stop()`.

## The material

A material has three parts. The **look** tells the six combiner stages what to calculate. The **pixel state** tells the GPU which tests to do and how to write the result. The **surface** connects them with textures and colors.

```cpp examples/triangle/main.cpp
constexpr auto color = material::keep(material::Raster);
constexpr auto look = material::look({{color, color}});
constexpr auto pixels = material::pixels(material::Opaque, material::NoDepth);
constexpr auto surface = material::surface(look, pixels);
```

`Raster` is the color that the GPU calculates between the vertices. `keep()` writes it with no change. A stage has two halves, one for RGB and one for alpha. Here the two halves are the same.

`Opaque` replaces the color of the target. `NoDepth` does no depth test, because the triangle is the only object.

The compiler calculates these four lines. If a look asks for something that the GPU cannot do, the program does not compile.

## The place of a corner

This example has no camera. `flat()` tells the engine that the vertices are already in the space of the screen. In this space, x and y go from −1 to 1. The screen is wider than it is high, thus a unit of x has more pixels than a unit of y. [Figure 12.2](img/triangle-space.svg) shows the two spaces.

![A square from minus 1 to 1 with a narrow triangle, and a screen of 400 pixels with an equal-sided triangle](img/triangle-space.svg)

*Figure 12.2. The same three corners in the space of the GPU and on the screen.*

```math
x_{pixel} = 200 + 200x \qquad y_{pixel} = 120 - 120y \qquad depth = -z
```

The program uses a radius of 0.48 in x and 0.80 in y. The two numbers give 96 pixels: 0.48 × 200 and 0.80 × 120. Thus the triangle keeps its shape when it turns. The next table gives the corners of the first picture.

| Corner | Angle | x | y | Pixel | Color |
|---|---:|---:|---:|---|---|
| A | 0° | 0 | 0.80 | 200, 24 | 255, 32, 32 |
| B | 120° | 0.416 | −0.40 | 283.1, 168 | 32, 255, 32 |
| C | 240° | −0.416 | −0.40 | 116.9, 168 | 32, 32, 255 |

*Table 12.1. The three corners. All have z = −0.5, which gives a depth of 0.5.*

## The color of one pixel

The GPU gives each pixel three weights, one for each corner. The weights add to 1. A weight is 1 at its corner and 0 on the opposite side.

Look at the pixel in column 200 and row 72. Its center is at (200.5, 72.5). The height of the triangle is 144 pixels, from row 24 to row 168. Only the row changes the weight of A:

```math
w_A = \frac{168 - 72.5}{144} = 0.663
```

The other two weights are 0.171 for B and 0.165 for C. The pixel is near the center line, thus they are almost the same. The color of the corners is 32 plus 223 in one channel. This table gives the color of the pixel.

| Channel | Calculation | Result | Software PICA200 |
|---|---|---:|---:|
| Red | 32 + 223 × 0.663 | 179.9 | 179 |
| Green | 32 + 223 × 0.171 | 70.2 | 70 |
| Blue | 32 + 223 × 0.165 | 68.9 | 68 |

*Table 12.2. The color of the pixel (200, 72). The GPU keeps 8 bits and removes the fraction.*

The triangle has 11,970 pixels, one eighth of the screen. The GPU does this calculation for each one of them.

## The draw

This function records one step.

```cpp examples/triangle/main.cpp
bool draw(float angle) {
    gx::viewport(0, 0, 400, 240);
    gx::scissor(0, 0, 400, 240);
    gx::flat(projection);
    gx::clearColor(0x101526ff);

    auto* vertices = gx::vertices<gx::PlainVertex>(3);
    if (!vertices) {
        return false;
    }
    for (unsigned i = 0; i < 3; ++i) {
        const float a = angle + i * 2.0943951f;
        // Use the same radius in pixels on each axis.
        vertices[i] = {0.48f * std::sin(a), 0.80f * std::cos(a), -0.5f, {32, 32, 32, 255}};
        vertices[i].color[i] = 255;
    }
    gx::batch(&surface, gx::eye(), gx::Primitive::Triangles, vertices, 3);
    return true;
}
```

1. `viewport()` and `scissor()` select the full screen. Each picture also starts in this condition.
2. `flat()` sets the projection. Here it is a matrix that changes nothing.
3. `clearColor()` sets the color of the empty screen. The value has the order red, green, blue, alpha.
4. `vertices()` gives memory that the GPU can read. The engine keeps it until the picture is complete.
5. `batch()` records the draw. `eye()` is a pose with no movement.

The worker makes a list of 1,096 words from this record. [Chapter 3](03-command-lists.md) shows all the words of this list. Most of them set the state at the start of a picture. The triangle itself adds 170 words.

## Build and run

Do these steps for the console or an emulator:

1. Install devkitPro with the 3DS tools, CMake 3.21, Ninja and Python 3.9 or later versions.
2. Make sure that `DEVKITPRO` contains the path of devkitPro.
3. Go to the folder of the engine and run these commands:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake"
cmake --build build
```

4. Open `build/triangle.3dsx` in the Homebrew Launcher of the console or in Azahar.

You can also draw the example on a computer. The software PICA200 of [Chapter 20](20-software-pica.md) then writes a PNG file. The first number is the count of steps. The last number is the scale.

```sh
cmake -S host -B build/host -G Ninja && cmake --build build/host
build/host/triangle 1 triangle.png 4
```

## Try these changes

This table gives four changes that show how the parts operate.

| Change | What you see |
|---|---|
| Set the first color to `{0, 0, 0, 255}` | One corner is black, and the dark color spreads to the center. |
| Use `Primitive::Strip` with four vertices | Two triangles that use the same side. |
| Use `material::Added` for `material::Opaque` | The triangle adds its light to the background. |
| Set `z` to 0.5 | No triangle. It is behind the far plane, and the GPU removes it. |

*Table 12.3. Changes to `examples/triangle/main.cpp`.*

<!-- navigation -->

---

[← The parts of the engine](11-architecture.md) · [Contents](README.md) · [A cube with depth →](13-cube.md)
