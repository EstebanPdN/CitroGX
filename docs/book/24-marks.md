# Marks

![A block goes from a caster to the ground. Its front has the mark +1 and its back has −1](img/open-24.svg)

**Each pixel has eight bits that have no color. The engine calls them marks. They make shadows that bend across steps, and light that uses no vertices.**

## Inside or outside

A shadow is a volume: all points that the light cannot see. A pixel of the ground is dark if its point is in this volume. Franklin Crow described this in 1977.[^1]

You can find the answer with a count. Follow a line from the camera to the ground, and count the sides of the volume. Add one for each front side, and subtract one for each back side. [Figure 24.1](img/mark-rays.svg) shows three lines:

1. **In front of the volume.** The line finds no side. The count is 0.
2. **In the volume.** The line goes through the front side. The ground comes before the back side. The count is 1.
3. **Behind the volume.** The line goes through the two sides. The count is 0 again.

![A camera, a caster and a ground with a step. Three lines cross the sides of a slanted block](img/mark-rays.svg)

*Figure 24.1. The red ground is in the shadow. It has a step, and the shadow follows it.*

The GPU does this for all pixels together. The depth buffer holds the ground. A side of the volume passes the depth test only if it is nearer than the ground, and the stencil buffer keeps the count.

[^1]: Franklin C. Crow. *Shadow Algorithms for Computer Graphics*. SIGGRAPH, 1977. Everitt and Kilgard (2002) name Tim Heidmann as the first person who used the stencil buffer for it, in 1991.

## Nine shadows

The island has nine volumes: the tower, the house, five trees, the keeper and the robot. [Figure 24.2](img/cg-marks-with.jpg) shows the steps for the figures.

| The volumes | After the front sides of the robot |
|---|---|
| ![Red blocks go from the figures to the ground](img/cg-marks-blocks.jpg) | ![Flat areas in violet. The area of the robot is too large](img/cg-marks-front.jpg) |
| **After its back sides** | **After the paint** |
| ![The areas have the shape of the shadows](img/cg-marks-back.jpg) | ![The keeper and the robot with their shadows on the grass](img/cg-marks-with.jpg) |

*Figure 24.2. Violet pixels have one mark, and red pixels have two or more.*

The sides are invisible draws. They write no color and no depth, only marks:

```cpp examples/scenes/island.cpp
const auto part = [&](native::Cull cull, gx::Marks marks, unsigned bit) {
    return gx::keepSurface(marked(surface(none, unseen(DepthTested, cull)), marks, bit));
};
...
for (unsigned n = 0; n < blocks; ++n) {
    order[n]->draw(part(native::Cull::Back, gx::Marks::Set, n % 8), still);
    order[n]->draw(part(native::Cull::Front, gx::Marks::Unset, n % 8), still);
}
```

Then one rectangle covers the screen. The stencil test keeps only the pixels with a mark, and the blend multiplies them by a violet color. A second rectangle sets all marks to 0.

The example draws the figures after this. Their ramp already gives them a dark side, and a second shadow on it is not necessary.

## Two shadows are not darker

A point is in the sun or it is not. If a tree and a house keep the sun from the same grass, the grass does not become darker. [Figure 24.3](img/cg-marks-house.jpg) shows this behind the house.

| One mark for each volume | One paint for each volume |
|---|---|
| ![A house with a shadow. The area behind the roof has one tone](img/cg-marks-house.jpg) | ![The same house. The area behind the roof has two dark tones](img/cg-marks-twice.jpg) |

*Figure 24.3. The area at the right of the chimney is in the shadow of the tower and of a tree.*

There are two methods for many shadows. This table compares them for *n* volumes.

| Method | Draws | Overlap |
|---|---:|---|
| `Count` the front sides, then paint with the back sides and `Uncount` | 2*n* | Darker |
| `Set` and `Unset` one bit for each volume, then one paint | 2*n* + 2 | Correct |

*Table 24.1. Two methods for the shadows of a scene.*

A mark has eight bits, and the island has nine volumes. Thus the nearest and the farthest volume use the same bit. The example draws the nearest volume first. Its back side removes the mark, and then the far volume sets it. In the opposite order, the far shadow gets a hole.

## The seven operations

The next table gives the operations of the engine. Each one is a stencil test and an action.

| Operation | Test | If the depth test stops the pixel | If the pixel passes | Use in the Wind Waker port |
|---|---|---|---|---|
| `Count` | — | Keep | Add 1 | Front of a round shadow |
| `Uncount` | Number is not 0 | Subtract 1 | Subtract 1 | Paint of a round shadow |
| `Set` | — | Keep | Set one bit | Shadows, light from a mirror, water in a pot |
| `Unset` | — | Keep | Reset the bit | The back sides |
| `Clear` | The bit is 1 | Reset the bit | Reset the bit | Paint, and make the pixel ready for the next draw |
| `Where` | Number is not 0 | Keep | Keep | Particles in a marked shape |
| `Number` | — | Keep | Write a number | The names of the figures in a photo |

*Table 24.2. The values of `gx::Marks`. Set the member `marks` of a surface.*

`Clear` paints and removes a mark in one draw. Thus the second rectangle is not necessary if each bit has its own paint.

> [!CAUTION]
> Set all marks to 0 after an effect. The next effect reads the same byte.

## Light without vertices

The Wind Waker also uses this method for light. The lantern has three spheres. Where a sphere cuts the ground, the pixels get a mark, and one rectangle adds the color of the lantern. [Figure 24.4](img/cg-pool-with.jpg) shows the steps on the island.

| Without the lantern | Three spheres |
|---|---|
| ![The keeper on dark grass at dusk](img/cg-pool-without.jpg) | ![Three wire spheres around the lantern](img/cg-pool-spheres.jpg) |
| **Marks** | **With the lantern** |
| ![Three flat ovals in yellow, orange and red](img/cg-pool-marks.jpg) | ![The keeper in a pool of light with three tones](img/cg-pool-with.jpg) |

*Figure 24.4. Each sphere has one bit and adds one third of the light.*

The pool goes across the stones, and its border is a clean curve. The number of vertices of the ground has no effect. This is the solution for the floor of two triangles in [Figure 23.3](img/cg-cells-1.jpg).

## Names for pixels

`Number` writes a number from 0 to 255. If each figure writes a different number, the marks become a map of the picture: they tell which figure is on each pixel.

In The Wind Waker, the player has a camera, and the game must know who is in a photo. The port draws the figures with their numbers. Then `gx::readMarks()` copies the marks to memory, and the game counts the pixels. A person behind a wall has no pixels. The same method finds the object at a position on the screen.

## Limits

- **Keep the camera out of a volume.** If the camera is in it, the front side is behind the camera. The count is incorrect, and the shadow disappears. The volumes of the island start a short distance above the ground, below the camera.
- **A large volume is expensive.** It has two layers. If it covers the screen, it costs 1 ms. Make only the part near the ground.
- **The border is hard.** This agrees with a toon style. The HD mode of the port draws each outline four or eight times with small movements, and each sample gets one bit. The border then has four or eight tones.

The GameCube has no stencil buffer. The original game counts in the alpha channel of the picture. The PICA200 has a stencil buffer and an alpha channel. Thus the alpha stays free for the light above white.

<!-- navigation -->

---

[← Vertex light](23-vertex-light.md) · [Contents](README.md) · [Shadows →](25-shadows.md)
