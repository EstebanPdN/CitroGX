# Toon light

![A ball with a light side and a dark side above a strip with the same two tones](img/open-22.svg)

**A toon surface has one light side, one dark side and a hard border. The light becomes a texture coordinate, and a small image holds the border.**

[Figure 22.1](img/ww-link-steps.jpg) shows the two types of light in two games. The hair at the left has two colors of yellow and nothing between them. The arm at the right has a soft change from light to dark.

| The Wind Waker | Twilight Princess |
|---|---|
| ![Link from behind on a pier. A curved border divides his hair into bright and dark yellow](img/ww-link-steps.jpg) | ![Link from behind on a path. His skin and clothes have soft shades](img/tp-link-soft.jpg) |

*Figure 22.1. Link in the two ports, in the pixels of the console. This chapter shows the light at the left, and the next one shows the light at the right.*

## Why a step is difficult

The vertex program calculates the light of each vertex, and the GPU interpolates it. The result is soft, as the first robot in [Figure 22.2](img/cg-ramp-soft.jpg) shows. A toon surface must have a step.

The second robot has the step in the vertex program. Each vertex is dark or light, but the GPU makes a soft change between two vertices. The border follows the edges of the triangles.

Thus the step must occur in each pixel. The chip has no program for a pixel. But it has a function that can have any shape: a texture.

| Soft light | Step at each vertex | Step in each pixel |
|---|---|---|
| ![A robot with a soft change from light to dark](img/cg-ramp-soft.jpg) | ![The same robot. The border is soft and has corners](img/cg-ramp-vertex.jpg) | ![The same robot. The border is a clean curve](img/cg-ramp-two.jpg) |

*Figure 22.2. One model with one light. Only the third robot reads a ramp.*

## The light as a coordinate

The vertex program writes the quantity of light into a texture coordinate:

```math
s = \min\left(1,\ \max(0,\ N \cdot S)\right)
```

*N* is the direction of the surface, and *S* is the direction to the sun. The GPU interpolates *s*, and each pixel reads a small image at this position. The image is the **ramp**. In [Figure 22.3](img/toon-coordinate.svg), the ramp has its step at 0.42. The border goes through the middle of the triangle, and no vertex is near it.

![A triangle with soft light, a strip with a step, and the triangle with a hard border](img/toon-coordinate.svg)

*Figure 22.3. The light of three vertices, the ramp, and the result.*

This function makes the ramp of the example:

```cpp examples/scenes/kit.hpp
inline const native::Image* rampTexture(float edge = 0.40f, float soft = 0.05f) {
    return texture(
        6, 6, Clamped,
        [=](float s, float t) {
            return Texel{{0.86f * step(edge, edge + soft, s) + 0.14f * step(0.80f, 0.86f, s),
                          0.55f * step(0.16f, 0.22f, t) + 0.45f * step(0.46f, 0.52f, t), 0}};
        },
        false);
}
```

The image has 64 × 64 texels. Its border goes from 0.40 to 0.45, which is three texels. This small width removes the steps from the border. A second step at 0.80 makes the brightest areas white.

The next table gives the four rules for a ramp.

| Rule | Error without it |
|---|---|
| Clamp the coordinate. | The brightest pixel reads the dark end of the image. |
| Use the linear filter. | The border looks like a staircase. |
| Make no smaller levels. | The border of a far figure becomes gray. |
| Do not compress the image. | Eight texels get one base color, and the border moves. |

*Table 22.1. The rules for a ramp.*

## The stages

Three stages make the surface. The look `kToon` of the example uses the same three stages as 494 materials of The Wind Waker.

```stages
RGB = ramp.g × K1                # The light of a lamp. It goes to the buffer.
RGB = mix(C0, K0, ramp.r)        # The color of the shade or of the sun.
RGB = before × image + buffer    # The image, then the lamp.
```

*Figure 22.4. The stages of a toon surface. A fourth stage adds the fog.*

[Figure 22.5](img/cg-toon-light.jpg) shows the value of each step on the full picture.

| Light *s* | Red of the ramp | Color of the shade or of the sun |
|---|---|---|
| ![Two figures and a house in soft gray](img/cg-toon-light.jpg) | ![The same view in black and light gray, with hard borders](img/cg-toon-ramp.jpg) | ![The same view in violet and cream](img/cg-toon-colors.jpg) |
| **Image** | **Color × image** | **With shadows, sky and fog** |
| ![The flat colors of the figures, without light](img/cg-toon-image.jpg) | ![The figures with a light side and a violet side](img/cg-toon-product.jpg) | ![The finished picture with the sea and the sky](img/cg-toon-scene.jpg) |

*Figure 22.5. The surface of the island, one stage at a time.*

The next table gives the same steps for two pixels of the face.

| Step | Light side | Dark side |
|---|---:|---:|
| Light *s* | 168 | 42 |
| Red of the ramp | 219 | 0 |
| Color | 237, 228, 228 | 126, 116, 194 |
| Image | 250, 197, 160 | 250, 197, 160 |
| Result | 232, 176, 143 | 124, 90, 122 |

*Table 22.2. Two pixels of the face of the keeper.*

The dark side is not black. The game gives it a color of its own, and this color changes with the hour. A violet shade tells the player that the sky is blue. The constant C0 does the work of the ambient light.

The alpha of the second stage is free. The look writes red × `K0.a` into it: the light above white. The screen cannot show this value, but bloom reads it from the target in [Chapter 26](26-bloom.md).

## Two lights in one image

A sphere below a lamp in the evening has two borders: one from the sun and one from the lamp. One image can hold the two.

The sun gets the color (1, 0, 0), and the lamp gets (0, 1, 0). The vertex program adds the lights as usual. Then the red of the result is the quantity of sun, and its green is the quantity of lamp. The two values are one coordinate pair in a square image, as in [Figure 22.6](img/cg-ramp-image.jpg).

| Red: the step of the sun | Green: the step of the lamp | The ramp |
|---|---|---|
| ![A square with a dark left side and a light right side](img/cg-ramp-red.jpg) | ![A square with three horizontal bands](img/cg-ramp-green.jpg) | ![A square with areas in black, red, green, orange and yellow](img/cg-ramp-image.jpg) |

*Figure 22.6. The ramp. The sun goes from left to right, and the lamp goes from the bottom to the top.*

One read gives the two results. The first stage multiplies green by the color of the lamp and writes it to the buffer. [Figure 22.7](img/cg-lamp-scene.jpg) shows this at dusk.

| Light *t* | Green of the ramp |
|---|---|
| ![A soft light around a staff](img/cg-lamp-light.jpg) | ![The light has three tones with hard borders](img/cg-lamp-ramp.jpg) |
| **Green × color of the lamp** | **Result** |
| ![The same areas in brown and orange](img/cg-lamp-color.jpg) | ![The keeper at dusk. The lantern makes a pool of light with two tones](img/cg-lamp-scene.jpg) |

*Figure 22.7. The light of the lantern. The ground, the coat and the robot use the same ramp.*

The flame of a lantern flickers. The game changes only the quantity of its light. Thus the pool on the ground becomes larger and smaller, but its colors stay the same. This gives the fire of The Wind Waker its style.

## Change the style

The ramp is an image, and an artist can change it. The model, the stages and the cost stay the same. [Figure 22.8](img/cg-ramp-three.jpg) shows three ramps.

| Two tones | Three tones | Bands |
|---|---|---|
| ![A robot with one light tone and one dark tone](img/cg-ramp-two.jpg) | ![A robot with three tones](img/cg-ramp-three.jpg) | ![A robot with many bands](img/cg-ramp-bands.jpg) |

*Figure 22.8. The strip below each robot is its ramp.*

Lake and others described a texture as a ramp in 2000.[^1] The GameCube can make a coordinate from a lit color without a program, and The Wind Waker uses this for all of its figures. On the PICA200, the vertex program has this function.

[^1]: Adam Lake, Carl Marshall, Mark Harris, Marc Blackstein. *Stylized Rendering Techniques for Scalable Real-Time 3D Animation*. NPAR, 2000.

## The materials of a full game

The models of The Wind Waker have 8,494 materials, and 1,359 of them read a ramp. These are the figures and the objects that move. For the other materials, an artist painted the light into the vertex colors.

```bars
1 stage     693
2 stages    5601
3 stages    1056
4 stages    965
5 stages    136
6 stages    43
```

*Figure 22.9. The number of stages in the materials of The Wind Waker.*

Two materials of three have two stages. The game has 539 different programs, but ten of them make 76 % of the materials. Thus most draws do not use the full power of the chip. The images and the colors make the difference.

## Cost

A toon surface uses one of three texture units and two of six stages. The vertex program has ten instructions for each light, the same as for soft light.

<!-- navigation -->

---

[← Fog](21-fog.md) · [Contents](README.md) · [Vertex light →](23-vertex-light.md)
