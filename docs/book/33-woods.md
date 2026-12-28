# The woods in layers

![Five pictures in a stack: sky, ground, plants, people and interface](img/open-33.svg)

**The frame of Figure 1.1 has 384 draws. This chapter shows what each group of draws adds, what it costs, and how much of it the player sees.**

[Figure 33.1](img/woods-line.svg) puts all jobs of the GPU on one line, in their order.

![Four rows of colored blocks. Link and the shadows fill more than half of them](img/woods-line.svg)

*Figure 33.1. 388 jobs, 38.9 ms. Each block is one job. In the game, the draws share their lists, and the same picture has 13 jobs and costs 20.1 ms.*

The console measured each draw alone ([Chapter 10](10-cost.md)). Thus the times in this chapter are larger than in the game, but you can compare them. This table gives the groups.

| Group | Draws | Vertices | Pixels written | GPU time |
|---|---:|---:|---:|---:|
| Sky | 11 | 241 | 255,698 | 3.1 ms |
| Ground and walls | 9 | 1,682 | 117,959 | 2.3 ms |
| Plants | 3 | 2,440 | 21,698 | 1.4 ms |
| Soft edges | 3 | 299 | 38,449 | 0.6 ms |
| Rusl | 43 | 2,181 | 1,600 | 3.8 ms |
| Link | 110 | 6,576 | 5,047 | 9.9 ms |
| Grass | 6 | 736 | 2,913 | 0.7 ms |
| Shadows | 156 | 9,044 | 4,041 | 11.4 ms |
| Bloom | 3 | 12 | 106,240 | 2.3 ms |
| Interface | 24 | 116 | 7,340 | 1.6 ms |
| Not in view | 16 | 673 | 0 | 1.3 ms |

*Table 33.1. The other 0.8 ms are the clear and the transfer to the LCD. The bloom includes its copy.*

## The sky that nobody sees

The first draw gives a color to all 96,000 pixels. Ten more draws put clouds over it, as [Figure 33.2](img/tp-sky-first.jpg) shows. No draw tests the depth or writes it.

But the final picture has no sky. The cliff and the trees cover all of it.

| Draw 5 | Draw 11 |
|---|---|
| ![A smooth orange and pale sky](img/tp-sky-first.jpg) | ![The same sky with two bands of dark clouds](img/tp-step-sky.jpg) |

*Figure 33.2. The sky covers the screen 2.7 times.*

We removed the sky from the lists of seven frames and compared the pictures. The next table gives the result.

| Frame | Draws of the sky | GPU time | Part of the screen with sky |
|---|---:|---:|---:|
| Woods | 11 | 3.1 ms | 0.0 % |
| Path | 8 | 2.7 ms | 0.0 % |
| Children | 6 | 1.9 ms | 0.0 % |
| Spring | 7 | 4.0 ms | 0.2 % |
| Dusk | 11 | 3.0 ms | 0.3 % |
| Village | 9 | 4.6 ms | 0.7 % |
| Castle | 8 | 4.4 ms | 7.7 % |

*Table 33.2. In six of seven frames, less than 1 % of the screen shows the sky.*

A different order does not help. A pixel that the depth test rejects costs 85 % of a pixel that it accepts ([Chapter 8](08-tests.md)). Only a draw that is not in the list costs nothing.

The depth buffer can tell the program. It keeps the value 0 where no object covers the sky. Read one pixel in each tile of the last picture. If no value is 0, do not draw the sky in the next picture. Clear the screen with the color of the horizon, because the result is one picture late. The two ports do not use this method, and this book has no measurement of it.

## The ground and the walls

Nine draws make the ground, the gate, the rocks and the cliff. [Figure 33.3](img/tp-step-ground.jpg) shows two steps.

The largest draw of this group has 35 triangles and covers 55,777 pixels. It costs only 0.4 ms. This type of draw is the most efficient one for the GPU.

| The ground and the gate | The cliff |
|---|---|
| ![A brown path and a gate. An orange sky is between the hills](img/tp-step-ground.jpg) | ![The same path. A wall of rock covers the sky](img/tp-step-cliff.jpg) |

*Figure 33.3. The cliff covers the sky and the far parts of the ground.*

The ground uses all three textures and five stages. [Figure 33.4](img/tp-wood-map.jpg) shows each part for the full world.

| 1. Image | 2. Light map | 3. Vertex light |
|---|---|---|
| ![Grass and stones in even light](img/tp-wood-image.jpg) | ![A white ground with soft gray shadows of leaves](img/tp-wood-map.jpg) | ![Dark brown shapes with soft shades, without details](img/tp-wood-light.jpg) |
| **4. The product** | **5. The product × 4** | **6. With fog** |
| ![The scene, almost black](img/tp-wood-product.jpg) | ![The scene in warm evening light](img/tp-wood-gain.jpg) | ![The same scene, a small amount paler in the distance](img/tp-wood-fog.jpg) |

*Figure 33.4. The image and the vertex light are different for each material. One light map covers the full area.*

The five stages are:

```stages
RGB = light map + 45/255    # It goes to the buffer.
RGB = image × vertex
RGB = buffer × before
RGB = 4 × before
RGB = mix(fog, before, ramp)
```

*Figure 33.5. The material of the ground.*

The vertex program divides the light by 4, and stage 3 multiplies the result by 4. Thus the light of the evening can have the strength 4, and not only 1. The next table follows one pixel.

| Step | R | G | B |
|---|---:|---:|---:|
| Vertex light, divided by 4 | 64 | 53 | 47 |
| Light map + 45 | 255 | 255 | 255 |
| Image | 138 | 130 | 88 |
| Image × light | 35 | 27 | 16 |
| × 4 | 140 | 108 | 64 |
| With 7 % of fog | 135 | 105 | 66 |
| The LCD of the console | 134 | 105 | 66 |

*Table 33.3. The first six rows come from the software PICA200. The last row is a measurement.*

The gain has a cost: after stage 3, the values of a color have steps of 4. On a surface with an image, the player does not see these steps.

## Plants without triangles for leaves

Three draws add the trees and the bushes. They make 63,074 fragments, but only 21,698 become pixels. The alpha test and the depth test remove the others. [Figure 33.6](img/tp-layer-plants.jpg) shows the group.

| The plants alone | The picture |
|---|---|
| ![Tree trunks, bushes and fences on a violet ground](img/tp-layer-plants.jpg) | ![The path with trees at its two sides](img/tp-step-plants.jpg) |

*Figure 33.6. A leaf is a part of an image. The triangles around it are large.*

## A soft edge between two grounds

The path and the stones are a second ground on top of the first one. [Figure 33.7](img/tp-layer-edges.jpg) shows how the two mix.

These draws use the same triangles as the ground below them. Thus their depth is equal, and the test must accept an equal depth.

| The second ground | Its vertex alpha | The picture |
|---|---|---|
| ![A path with a soft end, a line of soil and flat stones](img/tp-layer-edges.jpg) | ![A gradient from black to white in the shape of the path](img/tp-edge-alpha.jpg) | ![The brown path goes into the grass without a line](img/tp-step-edges.jpg) |

*Figure 33.7. The vertex alpha is 0 where the path ends. The stones get their edge from the alpha of the image.*

## Two persons

Link and Rusl cover less than 7,000 pixels, but they have 40 % of the draws. [Figure 33.8](img/tp-pair-draws.jpg) gives each draw its own color.

| The picture | The triangles | One color for each draw |
|---|---|---|
| ![Link from behind and Rusl in front of the gate](img/tp-pair.jpg) | ![The two men as fine nets of colored lines](img/tp-pair-lines.jpg) | ![The two men in many small areas of color. The ground has two colors](img/tp-pair-draws.jpg) |

*Figure 33.8. Link has 110 draws and Rusl has 43.*

The formula gives 8.8 of the 9.9 ms of Link: 6.4 ms for the lists, 1.6 ms for the vertex programs, 0.8 ms for the triangles and 0.04 ms for the pixels. In the game, most of the first part goes away. The vertices and the triangles cost the same at each distance, because the model does not change.

One more actor is not in the view. Its 15 draws give no pixel, but they cost 1.2 ms. A test of its box against the view removes them ([Chapter 16](16-painter.md)).

## The same persons again

The shadows are the most expensive group. 153 draws put the two men and two small objects into a map of 256 × 128 pixels. Then three draws put the map on the ground. [Figure 33.9](img/tp-layer-shadows.jpg) shows the two steps.

A shadow does not use all the parts of a body. One closed shape with one matrix list for each person gives almost the same shadow. [Chapter 24](24-marks.md) and [Chapter 25](25-shadows.md) show methods with fewer draws.

| The map, one color for each draw | The shadows | The picture |
|---|---|---|
| ![Two small men and two other shapes on violet](img/tp-shadow-map.jpg) | ![The long shadow of Link and the short one of Rusl](img/tp-layer-shadows.jpg) | ![The two men with their shadows](img/tp-step-shadows.jpg) |

*Figure 33.9. 9,044 vertices change the light of 4,041 pixels.*

## Light and interface

The last steps change the full picture. One copy and three draws add the bloom, and 24 small draws add the interface. [Figure 33.10](img/tp-layer-bloom.jpg) shows the two layers and the final picture.

| The light that the bloom adds, × 4 | The interface | The final picture |
|---|---|---|
| ![Orange spots on black, at the wall and on the back of Link](img/tp-layer-bloom.jpg) | ![Three hearts and two buttons on violet](img/tp-layer-hud.jpg) | ![Link, Rusl and the interface in evening light](img/tp-step-hud.jpg) |

*Figure 33.10. The bloom is weak here. It costs 2.3 ms at each strength.*

## What the numbers tell

The next table puts the results in the order of their cost.

| Result | GPU time | What a program can do |
|---|---:|---|
| The shadows draw each person again | 11.4 ms | Use one simple shape for each shadow |
| Link has 110 draws | 9.9 ms | Put more parts and matrices in one draw |
| The sky is behind the trees | 3.1 ms | Do not draw it |
| 27 draws are not in the view | 2.4 ms | Compare the box of each part with the view |
| 35 triangles make most of the ground | 0.4 ms | Nothing. This is a good draw |

*Table 33.4. The fourth row includes draws from more than one group.*

The pixels of the world are not the problem of this frame. The problem is the number of small draws.

<!-- navigation -->

---

[← The interface](32-interface.md) · [Contents](README.md) · [Drawn and seen →](34-drawn-and-seen.md)
