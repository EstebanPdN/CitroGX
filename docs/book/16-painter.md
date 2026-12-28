# The painter

![A white plane with colored tiles in mixed order. Lines go down to a plane with the tiles in rows](img/open-16.svg)

**The painter reads the record of a step and writes a command list. It sends only the state that changes and only the triangles that the camera can see.**

## The sequence stays

The painter reads the record from start to end. It does not sort the draws. Only the game knows that glass comes after a wall.

For each draw, the painter does this:

1. Make sure that the list has space for one full draw.
2. Test the model against the view.
3. Write the registers that are different from the last draw.
4. Write the matrices.
5. Write the draw: 30 words.

## Only what changes

The GPU keeps each register until a command writes it again. The painter has a copy of the registers in memory. It compares the new value with this copy, and equal values make no command. [Figure 16.1](img/state-words.svg) shows the effect in a scene with 37 draws.

![A table of cells with one column for each draw. Most cells after the first columns are empty](img/state-words.svg)

*Figure 16.1. The words of each draw in the scene of [Figure 16.3](img/cg-culling-view.jpg). A dark cell has many words.*

The first draw writes 920 words. It must send the vertex program, and it must set each register. After it, the middle draw writes 54 words: 16 for a matrix, 30 for the draw and 8 for small changes. The full scene has 3,580 words, or 14 KiB. This table gives the cost of a change.

| Change | Words |
|---|---:|
| Vertices at a different address | 2 |
| One texture | 2 to 8 |
| One matrix | 16 |
| Six combiner stages | 36 |
| 20 matrices | 244 |
| The draw itself | 30 |

*Table 16.1. The words of each change in the list. Each new texture address also adds two words that empty the texture cache.*

Words are not the largest cost. The model in [Chapter 10](10-cost.md) gives 58 µs for each list and 0.14 µs for each triangle. But each draw also has a cost on the processor. Thus put the draws with the same surface together when their sequence is not important.

## A list has an end

A list has space for 163,840 words. Before each draw, the painter makes sure that the largest possible draw fits. If it does not fit, the painter closes the list and omits the other draws. The counter `lost` in `numbers()` increases.

The effect is a picture without its last objects, and not a GPU that reads past the end of the list. The list of a full castle room in the Wind Waker port has 34,228 words, one fifth of the space.

## Start from zero

The painter keeps its copy of the registers for one picture only. Each picture writes all state again: the target, the tests, the vertex program and the fixed vertex values. A system program can use the GPU between two pictures, for example the HOME Menu. After that, the registers hold unknown values.

This costs the 920 words of the first draw. It prevents a fault that is difficult to find: a picture that is incorrect only after a visit to the HOME Menu.

The first draw clears the color, the depth and the marks. It is a square with the size of the screen. The painter sets the depth map to 0 for this draw, thus each pixel gets the depth of the far plane. The chip also has a unit that fills memory. The engine does not use it, because this job can wait 2 ms for the system on an Old 3DS.

## What the camera sees

A game usually has more objects around the camera than in front of it. The GPU rejects a triangle that is not in the view, but only after the vertex program. The painter does an earlier test with boxes. [Figure 16.2](img/cg-culling-above.jpg) shows the result from above, and [Figure 16.3](img/cg-culling-view.jpg) shows the picture of the game.

![An island from above with a red view cone. Clusters in the cone are violet, at its edge orange, others pale](img/cg-culling-above.jpg)

*Figure 16.2. The 276 clusters of the island. Violet: in the view. Orange: on its edge. Pale: not in the view. The red lines are the view.*

![Mara and Tolo in front of a house, with a lighthouse at the left](img/cg-culling-view.jpg)

*Figure 16.3. The picture of the same camera.*

The view has six planes: left, right, bottom, top, near and far. The painter moves them into the space of the model. Then it tests a box with two calculations for each plane:

```cpp src/bounds.cpp
const float d = p[0] * c[0] + p[1] * c[1] + p[2] * c[2] + p[3];
const float span = std::fabs(p[0]) * e[0] + std::fabs(p[1]) * e[1] + std::fabs(p[2]) * e[2];
if (d < -span) {
    return kOutside;
}
if (d < span) {
    pending |= 1u << i;
}
```

The value `d` is the distance from the center of the box to the plane. The value `span` is half the size of the box in that direction. If the center is farther out than `span`, the box is fully out of the view.

The result also holds the planes that cross the box. For a smaller box in it, a test against the other planes is not necessary. Thus the test goes from large to small, and the next table gives its levels.

| Level | Box | If the box crosses the view |
|---|---|---|
| Model | One | Test its clusters |
| Cluster | One for 96 triangles | Test its runs |
| Run | Four for each cluster | Draw it |

*Table 16.2. The three levels for a model with one matrix.*

[Figure 16.4](img/clusters.svg) shows the two small levels. The converter calculates the clusters. The painter calculates the boxes of the runs when it sees a cluster for the first time, and it keeps them.

![A grid of squares and the two lines of a view. Squares on the lines have four strips](img/clusters.svg)

*Figure 16.4. Clusters and runs. Only a cluster on the edge gets the second test.*

Adjacent clusters go into one draw, because the indices are one row in memory. The next table gives the numbers of the island.

| Part of the island | Triangles | Part |
|---|---:|---:|
| Fully in the view | 3,070 | 16 % |
| Clusters on the edge | 5,188 | 27 % |
| Not in the view | 10,714 | 57 % |
| Omitted by the painter | 11,001 | 58 % |

*Table 16.3. The island has 18,972 triangles. The painter makes 26 draws with 2,004 words.*

## Figures

The most expensive part of a game is frequently a figure that nobody sees. In [Figure 16.5](img/tp-dusk-arm.jpg), Link stands beside the camera. He has 109 draws, and 100 of them make no pixel. They cost 9.3 ms of GPU time.

| The picture | Its part of Link |
|---|---|
| ![Rusl with a sword on his back speaks. An arm is at the left edge](img/tp-dusk.jpg) | ![Only the arm at the left edge, on an empty picture](img/tp-dusk-arm.jpg) |

*Figure 16.5. A frame of a test version of the Twilight Princess port. This version did not test its figures against the view.*

The next table gives the draws without a pixel in six frames. The camera sees some of them, but other objects cover them, or they are smaller than a pixel.

| Frame | Draws | Without a pixel | Their time | Part of the GPU time |
|---|---:|---:|---:|---:|
| Dusk | 455 | 188 | 16.4 ms | 29 % |
| Woods | 384 | 70 | 5.1 ms | 13 % |
| Castle | 321 | 36 | 5.1 ms | 12 % |
| Spring | 361 | 41 | 2.8 ms | 5 % |
| Village | 473 | 63 | 5.1 ms | 9 % |
| Children | 189 | 37 | 3.7 ms | 16 % |

*Table 16.4. Draws that change nothing on the screen. The console measured the times.*

A figure moves with its skeleton, thus one fixed box is not possible. The painter uses one box for each bone. It finds the vertices of the bone in the model and puts a box around them, in the space of the bone. The matrices of the current picture then move the boxes. If no box is in the view, the painter omits the group.

This calculation reads each index of the group. The painter does it one time for each model, and only for a limited number of indices in each picture. In the first pictures of a new level, a figure behind the camera can thus cost its full time.

<!-- navigation -->

---

[← The native format](15-native-format.md) · [Contents](README.md) · [The device →](17-device.md)
