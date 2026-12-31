# Vertex light

![A grid of triangles below a lamp. The triangles near the lamp are bright](img/open-23.svg)

**The vertex program calculates the light at each corner, and the GPU interpolates the result. A game can have many lights at a small cost, if its models have sufficient corners.**

## Four lights in one frame

[Figure 23.1](img/tp-light-all.jpg) divides the light of the woods into its parts. All surfaces are white, thus you see only the light.

| Ambient | Sun | Sky |
|---|---|---|
| ![The woods in one blue-gray color without shape](img/tp-light-ambient.jpg) | ![Orange light from the left. The right sides are black](img/tp-light-sun.jpg) | ![Weak gray light from the right](img/tp-light-sky.jpg) |
| **Lamp near the player** | **All light** | **Light × images, with fog** |
| ![The two men in weak brown light and some gray plants. All other parts are black](img/tp-light-lamp.jpg) | ![White figures and trees with warm and cold sides, and a shadow](img/tp-light-all.jpg) | ![Link and a man in front of a gate in the woods](img/tp-light-scene.jpg) |

*Figure 23.1. The light of the house of Link in the evening.*

- **The ambient light** is the same in all directions. It gives the dark sides a color.
- **The sun** gives the warm sides. It is above the trees at the left.
- **The sky** is a weak light from the opposite side. The dark sides get a shape from it.
- **The lamp** follows Link. It lights only the figures and the plants, and it separates them from the ground.

Each light has a color, a position, a distance curve and a cone. The program adds them:

```math
\mathrm{light} = \mathrm{ambient} + \sum_n C_n \cdot \max(0,\ N \cdot L_n) \cdot \frac{1}{k_0 + k_1 d_n + k_2 d_n^2} \cdot \mathrm{cone}_n
```

*N* is the direction of the surface, *L* is the direction to the light, and *d* is the distance. This table gives the colors of the frame. The value 1 is full light.

| Light | Red | Green | Blue |
|---|---:|---:|---:|
| Ambient | 0.31 | 0.39 | 0.42 |
| Sun | 2.06 | 1.08 | 0.70 |
| Sky | 0.63 | 0.63 | 0.55 |
| Lamp | 0.33 | 0.17 | 0.11 |

*Table 23.1. The lights of the woods. The memory of the console held these values.*

The sun is above 1, and a color of the GPU stops at 1. Thus the program divides the sum by four. The second stage of [Chapter 7](07-combiners.md) multiplies it by four again.

## Light from an artist

Some light does not change with the hour, for example the shade in a corner. The artist paints it into the vertex colors, and the program multiplies it by the other light. [Figure 23.2](img/tp-painted-light.jpg) shows this in Faron Woods.

| Painted light | Painted light × calculated light | Images |
|---|---|---|
| ![A white man between tree trunks with painted blue shades](img/tp-painted-light.jpg) | ![The man in warm light between violet trunks](img/tp-painted-sum.jpg) | ![The same view with flat images](img/tp-painted-image.jpg) |

*Figure 23.2. The trunks have dark lines that no lamp makes. The product of the last two pictures is the surface.*

The figures are white in the first picture. A figure moves, thus it has no light of its own in its colors.

## Too few corners

The GPU knows the light only at the corners. [Figure 23.3](img/cg-cells-1.jpg) shows one lamp above three floors.

| 4 corners | 25 corners | 625 corners |
|---|---|---|
| ![A floor of two triangles in one dark color](img/cg-cells-1.jpg) | ![A floor of 32 triangles with a bright star](img/cg-cells-4.jpg) | ![A floor of small triangles with a round pool of light](img/cg-cells-24.jpg) |

*Figure 23.3. The lamp is above the center. In the first floor, all corners are far from it, and the light disappears.*

The third floor is correct. By the factors of [Chapter 10](10-cost.md), its 625 vertices and 1,152 triangles cost approximately 0.25 ms. This is half of a full layer of pixels.

Select one of three solutions for a lamp above a large floor:

- **Divide the floor.** Make small triangles only near the lamp.
- **Use marks.** [Chapter 24](24-marks.md) makes a pool of light without corners.
- **Use an image.** Project a small picture of the light onto the floor, as [Chapter 25](25-shadows.md) does with a shadow.

## Four lights in one register

A register has four numbers, and a direction uses three of them. The usual program puts one light in a register. For four lights, it does each operation four times.

The Twilight Princess port turns this table. The first register holds the *x* of four lights, the second one holds the four *y*, and the third one holds the four *z*. [Figure 23.4](img/four-lights.svg) shows the two sequences. One instruction then operates on four lights.

![Four rows with x, y and z of one light. Then three rows with one letter for four lights](img/four-lights.svg)

*Figure 23.4. The same twelve numbers. The color shows the light.*

| Lights | One light at a time | Four lights at a time |
|---|---:|---:|
| Three | 80 | 70 |
| Four | 93 | 70 |
| Five | 106 | 83 |
| Six | 119 | 95 |
| Five, and four of them have cones | 173 | 83 |

*Table 23.2. The instructions for one vertex.*

This table shows that a cone has no cost in the new program. Link has 6,576 vertices in the frame of [Figure 23.1](img/tp-light-all.jpg). With 90 fewer instructions for each vertex, he costs 1.1 ms less.

## The lights of the engine

The engine has two lights for each surface. A light has a position in the world, a color and one number for its decrease with the distance. This is the sun of the six robots:

```cpp examples/materials/main.cpp
gx::Light sun{{-585, 623, 519}, {1, 1, 1, 1}, 0};
```

Ten instructions calculate one light. Constants of type bool skip them if a surface has no light.

```asm src/shaders/scene.v.pica
        add r6.xyz, lightPlace0, -r1
        dp3 r3.x, r6, r6
        mad r3.y, r3.x, lightPlace0.w, r1.w    ; r1.w is 1
        rsq r3.x, r3.x
        rcp r3.y, r3.y
        mul r3.x, r3.x, r3.y
        mul r6.xyz, r6, r3.x
        dp3 r6.x, r6, r2
        max r6.x, k.x, r6.x
        mad r5, r6.xxxx, lightColor0, r5
```

The first line makes the vector to the light. The next line gives the square of its length. `rsq` gives 1/*d*, and `rcp` gives 1/(1 + fall · *d*²). Their product makes the length 1 and decreases the light in one operation. The last three lines find the angle, remove negative light and add the color.

For a sun, use a position that is far away and a fall of 0. All vertices then have almost the same direction. The function `normals::directionalLight()` makes such a light from a direction. If a model has only painted colors, `normals::generate()` calculates its normals. See [Generate normals for painted meshes](../normals.md). For a room with ten lamps, find the two strongest lamps for each object on the processor.

## The other method: light in each pixel

The chip has a second unit for light. It calculates up to eight lights for each pixel, and tables give the shape of the bright spots. The next table compares the two methods.

| | Vertex program | Light unit |
|---|---|---|
| Result | One color for each vertex | One color for each pixel |
| Bright spots on a smooth body | Only with many vertices | Yes |
| Distance curve | Any equation | A table |
| Data of a vertex | Normal | Normal as a quaternion |
| Cost | Instructions for each vertex | Up to 4 clocks for each pixel and light[^1] |
| Use in the two ports | All light | — |

*Table 23.3. The two methods of the chip.*

The two games come from the GameCube, and this console has light only at the vertices. Their models have the correct number of vertices for it, and their images contain the bright spots. Thus the ports do not use the light unit. A new game with metal and wet stone can use it. The engine disables the unit in this version.

[^1]: The manufacturer gives this number for the core. No public test on a console confirms it. Maxim Kazakov, Eisaku Ohbuchi. *Primitive processing and advanced shading architecture for embedded space*. High Performance Graphics, 2011.

## Errors

This table gives four errors from the ports.

| Error | Cause | Correction |
|---|---|---|
| A king is too dark. | The program calculated each cone one time for the full body. | Calculate the cone for each vertex. |
| All plants in a room are black. | All of them got the light of the first plant. | Give each plant its own light. |
| A model has incorrect light after a stretch. | The normal turned with the matrix of the position. | Use the inverse matrix. The engine does this if the scale is not the same on all axes. |
| White is 254. | A 24-bit float cuts a small quantity. | Add a quarter of a level, as in [Chapter 4](04-vertices.md). |

*Table 23.4. Errors in the light, with their corrections.*

<!-- navigation -->

---

[← Toon light](22-toon-light.md) · [Contents](README.md) · [Marks →](24-marks.md)
