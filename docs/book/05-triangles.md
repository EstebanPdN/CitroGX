# Triangles

![A triangle on a grid of pixels](img/open-05.svg)

**The rasterizer changes three corners into pixels. If you know its rules, edges meet, far objects stay in the correct sequence, and hidden faces cost nothing.**

The vertex program gives a position with four parts: x, y, z and w. The GPU cuts the triangle at the edges of the view, divides by w, and finds the pixels that the triangle covers. [Figure 5.1](img/tp-woods-tri.jpg) shows the triangles of one picture.

![The triangles of two men on a path](img/tp-woods-tri.jpg)

*Figure 5.1. The triangles of two figures and a path in Twilight Princess. The path is one draw of 35 triangles, and it gives 55,777 pixels. The man at the back has 2,313 triangles. Half of them cover less than half a pixel.*

This picture shows the two types of triangles in a game. The ground has large triangles, and its cost is in the pixels. A figure has small triangles, and its cost is in the vertices.

## The view volume

The GPU keeps the part of a triangle that is in these limits:

```math
-w \le x \le w \qquad -w \le y \le w \qquad -w \le z \le 0
```

The limits of x and y are the same as in OpenGL. The limits of z are not the same. The near plane is at z = −w and the far plane is at z = 0. [Figure 5.2](img/clip-volume.svg) shows the volume.

![A pyramid without its top becomes a box](img/clip-volume.svg)

*Figure 5.2. The view before and after the division by w. The GPU changes the sign of z. Thus depth is 1 at the near plane and 0 at the far plane.*

A projection from a different system must get new numbers in its third row. This matrix is correct for the PICA200. It has a near distance n, a far distance f, a ratio a and a focal length c.

```math
\begin{bmatrix} c/a & 0 & 0 & 0 \\ 0 & c & 0 & 0 \\ 0 & 0 & \frac{n}{n-f} & \frac{n f}{n-f} \\ 0 & 0 & -1 & 0 \end{bmatrix}
```

The cube example contains the same matrix:

```cpp examples/cube/main.cpp
constexpr float nearPlane = 1, farPlane = 10;
constexpr float depthScale = nearPlane / (nearPlane - farPlane);
...
    {2 / aspect, 0, 0, 0}, {0, 2, 0, 0}, {0, 0, depthScale, depthScale * farPlane}, {0, 0, -1, 0}};
```

## Depth is not linear

After the division, the depth of a point at the distance d is almost n / d. Half of all depth values are between the near distance and two times this distance. Only a small number of values stays for the mountains. This table shows the effect.

| Distance | Depth | Step between two values |
|---:|---:|---:|
| 1 n | 1.000 | 0.00000006 n |
| 10 n | 0.100 | 0.000006 n |
| 100 n | 0.010 | 0.0006 n |
| 1,000 n | 0.001 | 0.06 n |
| 10,000 n | 0.0001 | 6 n |

*Table 5.1. Depth with 24 bits and a far plane at a large distance. n is the near distance.*

If two far surfaces are nearer to each other than one step, they flicker. Make the near distance two times larger, and each step becomes half as large.

This curve also has an advantage. On a flat surface, the depth changes by the same value from pixel to pixel, at any angle. [Chapter 27](27-occlusion.md) uses this to find corners.

## The screen stands on its side

The LCD of the console has an angle of 90°. Its first pixel is at the lower left, and it reads columns from the bottom to the top. The target of the GPU has 240 pixels in x and 400 in y. [Figure 5.3](img/turned-screen.svg) shows the two directions.

![The same picture two times: on the screen, and turned in memory](img/turned-screen.svg)

*Figure 5.3. The same picture on the screen and in memory. The engine turns the projection. Your program uses 400 × 240 and does not see the change.*

## Which pixels a triangle covers

A triangle covers a pixel if it covers the center of the pixel. If two triangles use the same two corners for an edge, each pixel of the edge belongs to one of them. There is no gap. If a corner is in the middle of an edge of a different triangle, gaps show. Artists call this a T-junction.

![Left: a triangle on a grid with points at the centers. Right: a line through 64 squares in the form of the letter Z](img/coverage.svg)

*Figure 5.4. Left: the pixels whose center is in the triangle. Right: the sequence of the 64 pixels of a tile in memory.*

The GPU stores a target in tiles of 8 × 8 pixels. In a tile, the pixels go along the path in the figure. Adjacent pixels are near each other in memory, and this helps the caches. Textures use the same sequence.

## Which side it shows

Most models have no holes. You see only the faces that look at the camera, and the other faces are behind them. The GPU can reject half of the triangles before it draws a pixel. The name of this step is **culling**.

The direction of the corners on the screen makes the decision. For the engine, a face is a *front* face if its corners go in the direction of a clock.

> [!NOTE]
> The leaves of a tree and the cloth of a flag have no back. If you draw only their front, the object goes out of view when the camera goes around it.

## What the GPU spreads

The GPU cuts the color of each corner to 8 bits. Then it mixes the corners for each pixel, with a correction for the distance. Thus a texture keeps its shape on a road that goes away.

The mix is linear in the space of the model. Thus a lamp above the center of a large triangle gives no light, because no corner is near it. [Chapter 23](23-vertex-light.md) shows this fault and three methods to hide it.

<!-- navigation -->

---

[← Vertices](04-vertices.md) · [Contents](README.md) · [Textures →](06-textures.md)
