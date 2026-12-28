# A cube with depth

![A violet cube on a grid with red dots at its corners. Lines divide its faces into triangles](img/open-13.svg)

**A cube must have a camera, a depth test and a texture. This chapter goes with one corner of the cube from the model to the screen.**

The second example turns a cube in front of a camera. [Figure 13.1](img/cg-cube-lines.jpg) divides its picture into four parts.

| Triangles | Vertex color | Texture | Color × texture |
|---|---|---|---|
| ![Lines of a cube. The lines of the faces at the back are thin and red](img/cg-cube-lines.jpg) | ![A cube with three flat colors: yellow, red and blue](img/cg-cube-color.jpg) | ![A cube with a gray and white checker pattern](img/cg-cube-image.jpg) | ![A cube with a pattern of light and dark squares in three colors](img/cg-cube-result.jpg) |

*Figure 13.1. The parts of the cube. The red lines belong to the faces at the back.*

## 24 vertices for 8 corners

A cube has 8 corners, but the example has 24 vertices. A vertex holds a position, a color and a texture coordinate. Three faces come together at each corner, and each face has its own color. Thus each corner has three vertices, as [Figure 13.2](img/cube-corners.svg) shows.

![A cube with 8 dots. At the right, its three visible faces apart, each with four dots](img/cube-corners.svg)

*Figure 13.2. The faces cannot use the same vertices, because their colors are different.*

The primitive `Quads` reads four vertices for each face. The GPU can draw only triangles. The engine supplies the indices 0, 1, 2 and 0, 2, 3 for each group of four. The indices are always the same, thus all quads use one table in memory.

## Front and back

The GPU finds the front of a triangle from the order of its corners on the screen. In this engine, the corners of a front face go clockwise. The example writes each face in this order, for an observer in front of the face.

```cpp examples/cube/main.cpp
constexpr auto pixels =
    material::pixels(material::Opaque, material::DepthWritten, gx::native::Cull::Back);
```

> [!NOTE]
> This is the order of the GameCube and the Wii. OpenGL uses the opposite order. If a model from a different source has holes, exchange two corners of each triangle.

`Cull::Back` rejects the triangles that go counterclockwise. At all times, 6 or more of the 12 triangles look away from the camera. The GPU rejects them before it calculates a pixel.

## The camera

A camera has two matrices. The **view** moves the world until the camera is at the center and looks along −z. The **projection** makes far objects smaller.

```cpp examples/cube/main.cpp
constexpr gx::Matrix view{{{1, 0, 0, 0}, {0, 0.8f, -0.6f, 0}, {0, 0.6f, 0.8f, -5}}};
constexpr float aspect = 400.0f / 240.0f;
constexpr float nearPlane = 1, farPlane = 10;
constexpr float depthScale = nearPlane / (nearPlane - farPlane);

// Map the near plane to NDC Z = -1 and the far plane to 0.
constexpr float projection[4][4] = {
    {2 / aspect, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, depthScale, depthScale * farPlane}, {0, 0, -1, 0}};
```

This view turns the world by 37° around the x axis and moves it 5 units away. Thus the camera looks down on the cube from a distance of 5.

The next table goes with one corner through all spaces. It is the corner (−1, 1, 1), the nearest one to the camera. The cube has an angle of 0.62 radians.

| Space | x | y | z | w | Calculation |
|---|---:|---:|---:|---:|---|
| Model | −1 | 1 | 1 | — | — |
| World | −0.233 | 1 | 1.395 | — | × matrix of the cube |
| Camera | −0.233 | −0.037 | −3.284 | — | × view |
| Clip | −0.279 | −0.074 | −0.746 | 3.284 | × projection |
| After the division | −0.085 | −0.023 | −0.227 | — | ÷ w |
| Screen | 183.0 | 122.7 | 0.227 | — | × 200 and × 120, depth = −z |

*Table 13.1. One corner in six spaces. The value w is the distance in front of the camera.*

The worker multiplies the matrix of the cube with the view. The vertex program uses the result and the projection. Thus the GPU goes from the model to the camera with one matrix.

## Depth

The GPU keeps the depth of each pixel in 24 bits: 1 at the near plane and 0 at the far plane. The curve is not a line. Near objects get most of the values, as [Figure 13.3](img/depth-curve.svg) shows.

![A curve that goes down fast from the near plane and slowly to the far plane](img/depth-curve.svg)

*Figure 13.3. The depth of each distance for this camera. Half of the values are for distances between 1 and 1.82.*

```math
depth = \frac{near}{far - near}\left(\frac{far}{distance} - 1\right)
```

The formula has two results for a game:

- **The near plane is important.** If you move it from 1 to 2, a far point gets approximately two times more values. A change of the far plane does almost nothing.
- **Depth is linear on a flat surface of the screen.** The effects of Part III use this property to find corners and edges.

`DepthWritten` compares each pixel with the target and keeps the nearer one. One cube without its back faces does not use the test, because no part of a cube is in front of a different part. For two cubes, the test is necessary.

## A texture from the program

The checker texture has 8 × 8 texels of 8 bits. The program writes it in each step to show how `keepImage()` operates. A game must write a fixed texture only one time.

```cpp examples/cube/main.cpp
auto* image = gx::keepImage(gx::native::PixelFormat::L8, 3, 3);
...
image->minFilter = image->magFilter = 0;
auto* texels = static_cast<std::uint8_t*>(gx::pixelsOf(image));
for (unsigned y = 0; y < image->height; ++y) {
    for (unsigned x = 0; x < image->width; ++x) {
        texels[gx::native::texelIndex(x, y, image->width)] = (x + y) % 2 ? 255 : 96;
    }
}
```

The size goes to `keepImage()` as a power of two: 3 means 8 texels. `texelIndex()` changes a column and a row into the position in memory, because the GPU stores texels in tiles. [Chapter 6](06-textures.md) shows this order. The filter 0 selects the nearest texel, thus the squares have hard edges.

The look multiplies the texture and the color of the vertex:

```cpp examples/cube/main.cpp
constexpr auto color = material::times(material::Image0, material::Raster);
constexpr auto look = material::look({{color, material::keep(material::Raster)}});
```

A light square keeps the color of the face. A dark square multiplies it by 96 / 255.

## The same parts in a game

A figure of a game has the same four parts and more triangles. [Figure 13.4](img/tp-horse-result.jpg) shows Link and Epona at the spring.

| Triangles | Vertex color | Texture | Color × texture |
|---|---|---|---|
| ![A rider on a horse from behind, as violet lines](img/tp-horse-lines.jpg) | ![The rider and the horse in one brown color with soft shades](img/tp-horse-light.jpg) | ![The rider and the horse with flat texture colors](img/tp-horse-image.jpg) | ![The rider and the horse in warm evening light](img/tp-horse-result.jpg) |

*Figure 13.4. Link and Epona in Twilight Princess. The result is four times brighter than the product, as [Chapter 7](07-combiners.md) shows.*

There is one difference. The colors of the cube are constant. The colors of the horse are the light of the evening, and the vertex program calculates them for each picture. [Chapter 23](23-vertex-light.md) shows this calculation.

## Two pictures for each step

The example makes 30 steps each second, and the LCD shows 60 pictures. The pose holds two matrices: one for the current step and one for the step before it. The engine draws the picture between them, as [Chapter 18](18-two-pictures.md) shows.

```cpp examples/cube/main.cpp
cube->pose.now = &cube->now;
cube->pose.before = &cube->before;
cube->pose.count = 1;
```

<!-- navigation -->

---

[← The first triangle](12-first-triangle.md) · [Contents](README.md) · [Materials →](14-materials.md)
