# Shadows

![A body in the light, a small map with its outline, and a ground with the same outline](img/open-25.svg)

**A shadow is the outline of a body from the direction of the light. The GPU draws this outline into a small picture and lays the picture on the ground.**

[Figure 25.1](img/tp-cast-with.jpg) shows a frame of Twilight Princess without and with its shadows. Without them, the figures do not touch the ground.

| Without shadows | With shadows |
|---|---|
| ![Link and three children on grass. No figure has a shadow](img/tp-cast-without.jpg) | ![The same view. Dark outlines go from the feet of the figures to the camera](img/tp-cast-with.jpg) |

*Figure 25.1. Link and the children in front of his house.*

## The body from the sun

The game draws each figure two times. For the second draw, the camera looks along the light. It has no perspective, because the rays of the sun are parallel. All parts get one white color, without light and without texture. The target is a small texture: the **map**. [Figure 25.2](img/tp-cast-map.jpg) shows the map of this frame.

![Five small figures in flat colors, seen from above, on a wide empty picture](img/tp-cast-map.jpg)

*Figure 25.2. The map has 256 × 128 pixels. Each color shows one draw. The real map is white on the bodies.*

The first figure gets an area of 128 × 128 pixels, and the others get 64 × 64. The map holds only two values: 255 for a body and 0 for nothing. It does not hold a distance. Thus a figure gets no shadow from a different figure, and no shadow from itself. In return, one texture read is sufficient.

The next table gives the work for the maps of four frames.

| Frame | Figures | Draws | Triangles | White pixels | Time |
|---|---:|---:|---:|---:|---:|
| Woods | 4 | 153 | 7,817 | 477 | 10.8 ms |
| Spring | 2 | 82 | 8,031 | 809 | 6.7 ms |
| Castle | 1 | 72 | 4,382 | 339 | 5.4 ms |
| Children | 5 | 55 | 4,744 | 677 | 4.1 ms |

*Table 25.1. The maps in test versions of the port, with one list for each draw.*

In the woods, 16 triangles make one white pixel. A simple body with 200 triangles can give almost the same outline. Most of the time goes to the 153 lists, as [Chapter 10](10-cost.md) shows. Thus use a simple model for the shadow, and put its parts in one draw.

## The outline on the ground

Then the ground gets a second draw, and its triangles read the map as a texture. The texture coordinate of a point comes from its position. This method is a **projective texture**.[^1]

```math
s = \frac{1}{2} + \frac{R \cdot (P - C)}{2h} \qquad t = \frac{1}{2} - \frac{U \cdot (P - C)}{2h}
```

*P* is the point, and *C* is the center of the figure. *R* and *U* are the right axis and the up axis of the camera in the sun. The camera sees an area with the width 2*h*.

[^1]: Mark Segal, Carl Korobkin, Rolf van Widenfelt, Jim Foran, Paul Haeberli. *Fast Shadows and Lighting Effects Using Texture Mapping*. SIGGRAPH, 1992.

Two stages are sufficient:

```stages
RGB = black  A = map × vertex alpha   # The outline and its strength.
RGB = mix(before, fog, amount)        # A far shadow gets the color of the air.
```

*Figure 25.3. The material of the ground in this draw.*

The blend is `Over`. The draw compares its depth with the target, but it does not write depth. An alpha test removes the pixels where the map is empty. In this frame, the draw covers 93,016 pixels and changes 3,607 of them, which is 4 %. It costs 0.61 ms.

These triangles are not the ones of the picture. They come from the simple mesh that the game uses for the feet of its figures. The processor finds the 107 triangles below the five figures and gives each corner its coordinate. [Figure 25.4](img/tp-cast-tests.jpg) shows the draw in four pictures.

| Triangles of the ground | Pixels of the map on the ground |
|---|---|
| ![Violet lines of large triangles on an empty picture](img/tp-cast-ground.jpg) | ![A chess board on the ground, with the figures as holes](img/tp-cast-texels.jpg) |
| **Tests** | **Alpha** |
| ![The ground in light blue. White outlines begin at the feet, and red areas are on the figures](img/tp-cast-tests.jpg) | ![Gray outlines on black](img/tp-cast-opacity.jpg) |

*Figure 25.4. One draw lays all outlines on the ground. White: a shadow. Light blue: the map is empty. Red: a figure hides the shadow. Dark blue: a figure hides the empty map.*

## Two surfaces at one depth

The shadow is a second surface at the position of the ground. The two have almost the same depth, and small differences in the numbers select the one that you see. In [Figure 25.5](img/tp-spring-patches.jpg), the shadow of Epona is almost gone.

| The ground at its position | After two movements |
|---|---|
| ![Epona and Ilia on the floor of the spring. The horse has only thin dark lines at its feet](img/tp-spring-patches.jpg) | ![The same view with a full shadow of the horse and of the girl](img/tp-spring-shadow.jpg) |

*Figure 25.5. Without the movements, the spring keeps 9 % of its shadow. The three other frames keep 97 % or more.*

The port moves the shadow away from the ground. [Figure 25.6](img/shadow-moves.svg) shows the two movements:

![A line of rough ground. A red arrow goes from a point to the sun, and a violet arrow continues to the camera](img/shadow-moves.svg)

*Figure 25.6. The ground here is rough, because the depth buffer rounds each value.*

1. **To the sun.** All triangles of one figure move by the same vector. If each triangle moves along its own direction, gaps open between adjacent triangles, and light lines show in the shadow.
2. **To the camera.** Each corner moves by 0.4 % of its distance plus 1.5 units. It moves along the line of its own pixel, thus its position on the screen stays the same.

## The pixels of the map

In the shadow of Link, one pixel of the map covers 13 pixels of the screen. [Figure 25.7](img/tp-cast-linear.jpg) compares four methods to read the map.

| Nearest | Linear | Four samples, linear | Map × 4, nearest |
|---|---|---|---|
| ![A shadow with large steps](img/tp-cast-nearest.jpg) | ![The same shadow with a soft border](img/tp-cast-linear.jpg) | ![A soft shadow with a rounder shape](img/tp-cast-four.jpg) | ![A sharp shadow with two arms](img/tp-cast-sharp.jpg) |

*Figure 25.7. The port uses the second method. The GameCube has four samples in each pixel of its map, as in the third picture. The map of the last picture uses 16 times the memory.*

The linear filter has no cost, and its soft border looks like the half shadow of a real sun. But it cannot add a detail that the map does not have. In the first three pictures, the arms are only one or two pixels wide.

## Short shadows

In the evening, a real shadow can be 20 times longer than its body. Then a small number of map pixels must cover a long area. The game prevents this. For its shadows, the light always comes from an angle of 53° or more above the ground. Thus a shadow has at most 0.75 times the length of the body.

## Shadows with the engine

CitroGX has a map with eight cells of 128 × 128 pixels. The island uses two of them for its figures. This is the core of the function that draws a cell:

```cpp examples/scenes/island.cpp
const V3 right = normal(cross({0, 1, 0}, kSun));
const SunView v{apply(place, {0, height / 2, 0}), right, cross(kSun, right), 0.62f * height};
const Matrix view{{{v.right.x, v.right.y, v.right.z, -dot(v.right, v.center)},
                   {v.up.x, v.up.y, v.up.z, -dot(v.up, v.center)},
                   {kSun.x, kSun.y, kSun.z, -dot(kSun, v.center) - range}}};
...
gx::silhouette(cell);
gx::camera(gx::Slot::Shadows, view, projection);
figure.draw(&solid, poseOf(place));
gx::picture();
```

1. `silhouette()` selects a cell and clears it.
2. The view gets the axes of the sun. The projection has no perspective.
3. The figure uses a look with one white stage. It writes no depth.
4. `picture()` goes back to the screen. Set the usual camera again after it.

The function `inSilhouette()` changes a position in a cell into a texture coordinate. The ground gets a grid with these coordinates. The grid ends half a texel before the edge, because the filter mixes the last texel with the next cell. [Figure 25.8](img/cg-cast-with.jpg) compares the result with the marks of [Chapter 24](24-marks.md).

| Two blocks with marks, as in Chapter 24 | Two cells of the map |
|---|---|
| ![The keeper and the robot with simple oval shadows](img/cg-cast-marks.jpg) | ![The outline of the keeper with hat and staff, and the outline of the robot](img/cg-cast-cells.jpg) |
| **Two grids on the grass** | **The shadows from the map** |
| ![Two red grids on the grass with the two shadows, without the figures](img/cg-cast-grid.jpg) | ![The keeper and the robot. Their shadows show the staff and the arms](img/cg-cast-with.jpg) |

*Figure 25.8. The same scene with the two methods. Each grid has 288 triangles.*

The next table gives the work of the two methods.

| | Marks | Outlines |
|---|---:|---:|
| Draws | 4 | 6 |
| Triangles | 304 | 9,820 |
| Pixels | 44,760 | 73,737 |
| Time from the formula of Chapter 10 | 0.3 ms | 2.3 ms |
| Paint on the full screen, one time | 1.0 ms | — |

*Table 25.2. The example draws its full models into the map. Simple models remove most of the 9,820 triangles.*

## Round shadows

For a small object, the outline is not necessary. A soft disc is sufficient for a heart or a stone. [Figure 25.9](img/tp-round-with.jpg) shows the disc below a heart at the gate of the castle.

| Rectangle | Image | Alpha | Result |
|---|---|---|---|
| ![The violet lines of two triangles](img/tp-round-corners.jpg) | ![A white disc with a soft border on a black rectangle](img/tp-round-image.jpg) | ![A gray disc. The heart cuts a part of it](img/tp-round-alpha.jpg) | ![A red heart above a stone floor with a soft dark disc](img/tp-round-with.jpg) |

*Figure 25.9. One rectangle on the floor. The image has 32 × 32 pixels.*

The GameCube makes this disc with five draws and a block, almost as the marks of [Chapter 24](24-marks.md). The block bends the disc across steps. The port uses one rectangle, because most of these objects are on a flat floor. Three discs in one draw cost 0.06 ms.

## A map with distances

The HD mode of the Wind Waker port uses a stronger method from 1978.[^2] Its map holds the distance from the sun to the nearest surface. A point is in the shadow if its own distance is larger. Thus each object can have a shadow on all others and on itself.

[^2]: Lance Williams. *Casting Curved Shadows on Curved Surfaces*. SIGGRAPH, 1978.

The PICA200 has a unit for this. A draw can write 24 bits of distance into a map. Then texture unit 0 compares the distance of a pixel with four texels and gives the mean of the four results. [Figure 25.10](img/cg-sun-with.jpg) shows the maps and the result.

| The island from the sun | The area near the keeper |
|---|---|
| ![The island from above in violet tones. Near parts are light](img/cg-sun-near.jpg) | ![The keeper and the robot from above in violet tones](img/cg-sun-close.jpg) |
| **The result of the comparison** | **The light with shadows** |
| ![A white picture. The parts without sun are black](img/cg-sun-light.jpg) | ![The keeper in the sun. The hat and the hand have shadows on the body](img/cg-sun-with.jpg) |

*Figure 25.10. A program calculated these pictures with the rule of the unit. The renderer of this chapter and the software PICA200 do not use this unit. The optional `CitroGX::HD` renderer does.*

A direct comparison is not possible. The map has one distance for each texel, and a surface has many distances in the same area. Thus the port moves the point before the comparison:

```math
light = mean_{2 \times 2}\left[\,d_{sun}(P + 1.6\,q\,N) - 2\,q \le map\,\right]
```

The value *q* is the width of one texel in the world. The point goes 1.6 texels along the normal *N* and 2 texels nearer to the sun. [Figure 25.11](img/cg-sun-stripes.jpg) shows the errors that select these numbers.

| No movement | No movement along the normal |
|---|---|
| ![Fine dark lines cover the hat and the grass](img/cg-sun-stripes.jpg) | ![A wall with dark teeth at its left edge and at the door](img/cg-sun-teeth.jpg) |
| **14 texels to the sun** | **One comparison, no mean** |
| ![The shadow of the hat is not on the face](img/cg-sun-far.jpg) | ![A shadow on the grass with a border of steps](img/cg-sun-steps.jpg) |

*Figure 25.11. Four errors of a map with distances.*

A small *q* makes all errors smaller. Thus the port uses three maps, as this table shows.

| Map | Size in texels | Width in units | *q* in units | The port draws it |
|---|---:|---:|---:|---|
| Near | 512 × 512 | 1,280 | 2.5 | In each step, for objects that move |
| Player | 256 × 256 | 228 | 0.9 | In each picture |
| Far | 512 × 512 | 14,000 | 27.3 | One time, for objects that do not move |

*Table 25.3. The maps of the HD mode. Link has a height of approximately 100 units. The near map also gets the world again if the sun or the camera moves far.*

The map of the player costs 0.4 to 0.7 ms on a New Nintendo 3DS. It gives the shadow of the hand on the body, because its *q* is smaller than the hand.

## Select a method

This table gives a rule for each type of object.

| Method | Shape | Position of the shadow | Largest cost |
|---|---|---|---|
| Disc | Round | A flat floor | One small rectangle |
| Outline | The true body | The surface that you draw again | The figure again |
| Marks | A simple block | All surfaces | Two rectangles on the full screen |
| Map with distances | All objects | All surfaces and the object itself | The world again, one texture unit and one stage |

*Table 25.4. Four methods. A game can use all of them in one picture.*

For two maps with different resolutions, [Keep directional shadows stable](../shadows.md) gives the bounds of the casters and the mix between the maps. [Choose a renderer](../techniques.md#select-a-shadow-technique) compares these methods with the maps of `CitroGX::HD`.

## Faults

[Figure 25.12](img/tp-boulder-after.jpg) shows a fault that the port had for many versions. A large stone falls from above, and its shadow is the only sign of the danger.

| Before | After |
|---|---|
| ![Link in a brown cave. The ground around him is bright](img/tp-boulder-before.jpg) | ![The same cave. A large round shadow covers Link and the wall](img/tp-boulder-after.jpg) |

*Figure 25.12. Two pictures from a New Nintendo 3DS. The first version did not draw the shadow of this object.*

This table gives more faults and their corrections.

| Fault | Cause | Correction |
|---|---|---|
| Light lines in a shadow on a rock | Each triangle moved along its own normal | One vector for all triangles |
| A shadow in the air behind a wall | The draw had the two sides of the ground | Draw only the front sides |
| A long dark stripe on a steep wall | The wall is almost parallel to the light | Make the shadow weaker on such a wall |
| Parts of a second figure in the shadow | A coordinate went out of its cell | Cut the triangles at the border of the cell |
| Time for a shadow that nobody sees | The map came before the test | Test if the ground is in the view, then draw the map |

*Table 25.5. Faults of the Twilight Princess port.*

<!-- navigation -->

---

[← Marks](24-marks.md) · [Contents](README.md) · [Bloom →](26-bloom.md)
