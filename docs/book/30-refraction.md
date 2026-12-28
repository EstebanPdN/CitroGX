# Refraction

![A moved grid above a copy of the screen. Red lines join its corners with the copy](img/open-30.svg)

**Hot air, glass and water move the picture behind them. The GameCube does this with one image that moves a second one. The PICA200 cannot do this, thus the ports use five different methods.**

In Twilight Princess, a barrier of light closes the castle. Its golden pattern is not in an image. The pattern shows only because it moves the clouds behind it. [Figure 30.1](img/tp-barrier-after.jpg) shows the first version of the port, which had only the clouds, and the correct version.

| Before | After |
|---|---|
| ![A dark castle tower in front of brown clouds](img/tp-barrier-before.jpg) | ![The same tower. The clouds show a pattern of straight lines and corners](img/tp-barrier-after.jpg) |

*Figure 30.1. 39.4 % of the pixels agreed with the reference before the change, and 83.3 % after it.*

## The function that is missing

A texture unit reads an image at a coordinate. On the GameCube, the color of one image can change the coordinate of a second image. This occurs in each pixel. The PICA200 calculates the coordinates from the corners of the triangle, and no image can change them. [Figure 30.2](img/read-through.svg) compares the two machines.

![Two diagrams. On the GameCube, image A gives an offset to the coordinate of image B. On the PICA200, this path is crossed out](img/read-through.svg)

*Figure 30.2. On the PICA200, image A can only go to the combiner.*

Thus each method in this chapter does one of two things. It moves the corners of a mesh, or it changes the images before the game starts.

## A grid for hot air

Hot air moves the full picture by a small distance. The movement is smooth, thus a grid can hold it:

1. Copy the screen into a texture.
2. Draw a grid of 12 × 8 cells above the screen.
3. Give each corner the coordinate of its own position plus a small offset.
4. Let the GPU calculate the coordinates between the corners.

[Figure 30.3](img/tp-haze-strong.jpg) shows the four pictures of this effect. For print, the movement is four times larger than in the game.

| The scene | The grid and its offsets |
|---|---|
| ![Link and Rusl on a path in the woods in the evening](img/tp-haze-scene.jpg) | ![The same scene, pale, below a net of violet lines with red lines at the corners](img/tp-haze-strong-grid.jpg) |
| **Result, four times too strong** | **Change with the strength of the game, × 4** |
| ![The trees and the persons have curves like in a moved mirror](img/tp-haze-strong.jpg) | ![White outlines of the trees and the persons on black](img/tp-haze-change.jpg) |

*Figure 30.3. The scene Woods with the pass of the port. The grid has 117 corners. Red lines show the offsets, × 4.*

Two waves give the offset of a corner. *A* is the strength and *t* is the time. The corner is at column *a* and row *e*, and these two values go from 0 to 1:

```math
\Delta s = A \sin(t + 19\,e + 5\,a) \qquad \Delta t = A \cos(1.31\,t + 23\,a - 7\,e)
```

The large factors 19 and 23 give adjacent corners very different offsets. The factor 1.31 makes the two waves run at different speeds, thus the same movement occurs again only after a long time. In the game, the strength is 2.0 pixels to the side and 1.2 pixels up and down.

Three rules make the grid correct:

- The corners at the border do not move. Thus no pixel reads a position that is not in the copy.
- The copy comes before the interface. Thus the texts and the map do not move.
- With the 3D effect on, the two eyes use the same offsets. If not, the picture hurts the eyes.

On the GameCube, nine particles of the size of the screen made this effect. The port replaces them with one draw of 96,000 pixels.

### Hot air that is far away

In the desert, the air moves only in the distance. The material adds the opacity of [Chapter 28](28-depth-of-field.md): the depth buffer, read as a color, sets the opacity of the moved copy. [Figure 30.4](img/tp-haze-far.jpg) shows the result.

| Opacity of the moved copy | Only the far part moves | The castle, with movement in all parts |
|---|---|---|
| ![A black picture with gray and white trees in its upper part](img/tp-haze-far-opacity.jpg) | ![Link and Rusl in the woods. The persons and the ground are straight](img/tp-haze-far.jpg) | ![A wolf in front of a castle gate. The stones of the wall and of the floor have waves](img/tp-haze-castle.jpg) |

*Figure 30.4. The castle uses the strong setting of Figure 30.3.*

## Hot air of one fire

A grid can also be small. The Wind Waker port draws a rectangle above each fire and cuts it into 8 × 8 cells. The example does the same, as [Figure 30.5](img/cg-air-grid.jpg) shows.

| Without the effect | The grid | With the effect |
|---|---|---|
| ![A robot near a fire with a pot, in a cave with an opening to the sea](img/cg-air-none.jpg) | ![The same scene, pale, with a red grid above the fire](img/cg-air-grid.jpg) | ![The same scene. The wood above the fire and the edge of the opening are not straight](img/cg-air-with.jpg) |

*Figure 30.5. The grid has 81 corners and 128 triangles. It stands in the world, thus objects in front of it hide it.*

The material reads the copy at the position of the pixel on the screen. The generator `Screen` calculates this position, and the texture coordinate of the vertex is the offset:

```cpp examples/scenes/cave.cpp
// The picture behind the draw. The vertex coordinate moves the place of the sample.
constexpr native::Look kBehind =
    from(look({{keep(Image0), keep(Raster)}}), 0, native::Generator::Screen, true);
```

The offset is 0 at the edge of the grid. Without this rule, the player sees the rectangle:

```cpp examples/scenes/cave.cpp
            // Zero at the edges, so that the picture stays whole there.
            const float edge = (1 - x * x) * std::sin(y * 3.14159f);
            const float waveS = std::sin(9 * y - 6 * seconds + 2 * x),
                        waveT = std::sin(7 * y - 7 * seconds + 3 * x + 1);
```

A position on the screen is a division by *w*. If the CPU divides at the corners, the result is correct only for a shape that is parallel to the screen. A flat ring on water near the camera is not. In Twilight Princess, such a ring showed parts of the hair of Link in the water. The vertex program must send *w*, and the texture unit divides in each pixel.

## A pattern of three products

The barrier of the castle is a different problem. Its pattern moves the clouds by up to half of their size, and the lines are thin. A grid with sufficient corners for these lines is too large. The next idea does not move a coordinate. It calculates the result with a multiplication. [Figure 30.6](img/tp-lines-maze.jpg) shows the task with two images that a program made for this book.

| Image A, the pattern | Image B, the clouds | B, moved by A: the target |
|---|---|---|
| ![White paths in a black labyrinth](img/tp-lines-maze.jpg) | ![Soft gray clouds](img/tp-lines-clouds.jpg) | ![The clouds with the pattern of the labyrinth in them](img/tp-lines-through.jpg) |

*Figure 30.6. A white line reads the clouds at one position. A black line reads them half of an image away.*

Only two numbers set the result: the position in the clouds and the brightness of the pattern. Thus a table can hold all results. It has one row for each position and one column for each brightness.

A table can be a sum of products. Each product has one number for each row and one number for each column. This is the **singular value decomposition**, and it puts the most important product first. [Figure 30.7](img/tp-table-2.jpg) shows a part of the table and its first three products.

| The table | Product 1 | Product 2 | Product 3 | Their sum |
|---|---|---|---|---|
| ![A square of gray cells with diagonal bands](img/tp-table.jpg) | ![Horizontal gray bands](img/tp-table-1.jpg) | ![Areas in red and violet](img/tp-table-2.jpg) | ![Other areas in red and violet](img/tp-table-3.jpg) | ![The diagonal bands, softer](img/tp-table-sum.jpg) |

*Figure 30.7. Down: 64 positions in one row of the clouds. Across: 32 values of the pattern. Violet adds light and red removes it.*

The factors go into two images. The three numbers of a position are the red, green and blue of image 0. The three numbers of a brightness are the colors of image 1. Then one stage does all the work, because `dot3` adds three products:

```stages
RGB = dot3(I0, I1)  # (2 R0 − 1)(2 R1 − 1) + the same for G and B.
```

*Figure 30.8. A stage has a range of 0 to 1. Thus the images store each factor f as (f+1)/2.*

[Figure 30.9](img/tp-lines-sum-3.jpg) shows the two images and the result with one, two and three products.

| Image 0, factors of the position | Image 1, factors of the pattern | One product |
|---|---|---|
| ![Soft clouds in yellow, pink and violet](img/tp-lines-place.jpg) | ![The labyrinth in orange and pink](img/tp-lines-value.jpg) | ![Gray clouds, almost without a pattern](img/tp-lines-sum-1.jpg) |
| **Two products** | **Three products** | **The target** |
| ![Gray clouds with the pattern in some areas](img/tp-lines-sum-2.jpg) | ![Gray clouds with the pattern in all areas](img/tp-lines-sum-3.jpg) | ![The clouds with the pattern of the labyrinth in them](img/tp-lines-through.jpg) |

*Figure 30.9. The clouds and the pattern can move separately, because each image has its own coordinate.*

The next figure gives the error of each version.

```bars levels
Clouds without the pattern    39.3
One product                   18.9
Two products                  15.7
Three products                13.0
```

*Figure 30.10. The mean error against the target, from 0 to 255. The images of the game give 12 to 16 with three products, and 35 to 47 without the pattern.*

> [!CAUTION]
> Use RGBA8 for these two images. They contain numbers, not colors. ETC1 and RGB565 change the numbers, and the sum becomes incorrect.

A small mean error is not sufficient. An earlier method gave almost the same number, but its lines had half of their strength. The lines cover a small number of pixels, thus the mean does not show this fault. Look at the pictures at the size that the player sees.

## A mean for thin lines

A portal has thin bright lines in front of small clouds. Here the lines move the clouds too, but by 5.6 texels at most. The table of this movement has six important products, and a stage can add only three.

![A black ceiling with red lines and circles above a figure](img/tp-portal.jpg)

*Figure 30.11. A portal on the console.*

A line is thin, and it moves the clouds from one end of the movement to the other. Thus the player sees the mean of all texels on this line. The port calculates this mean before the game starts and stores it in the image. [Figure 30.12](img/tp-portal-with.jpg) shows the method.

| The lines | The clouds | Mean along the movement |
|---|---|---|
| ![Thin white lines of a labyrinth](img/tp-portal-lines.jpg) | ![Small clouds in white and black](img/tp-portal-clouds.jpg) | ![The same clouds, softer in one direction](img/tp-portal-mean.jpg) |
| **The target** | **Lines × clouds** | **Lines × mean** |
| ![Lines with sharp changes in their light](img/tp-portal-true.jpg) | ![Lines with large dark areas](img/tp-portal-none.jpg) | ![Lines with soft changes in their light](img/tp-portal-with.jpg) |

*Figure 30.12. In the game, the mean error went from 20.7 to 14.6 levels. The draw costs the same.*

## One offset for a shine

The skin of a Zora has a shine. Its coordinate comes from the normal, and an image of noise moves it. The player sees the position of the shine, not the noise. Thus the port moves the full shine by the mean of the noise, and that is one constant. [Figure 30.13](img/tp-zora-after.jpg) shows how important the constant is.

| Without the offset | With the mean of the noise |
|---|---|
| ![A sleeping Zora. Its face is pale green, with a dark area around the eye](img/tp-zora-before.jpg) | ![The same Zora. Its face is dark, with a soft light on the forehead](img/tp-zora-after.jpg) |

*Figure 30.13. Without the offset, the shine is on a different side of the head. 54.7 % of the pixels agreed with the reference before the change, and 88.4 % after it.*

## Select a method

This table selects the method from the movement.

| Movement | Method | Cost |
|---|---|---|
| Small and smooth, the full screen | A grid above a copy of the screen | One copy and one draw |
| Small and smooth, on a mesh | An offset for each vertex | 160 to 270 CPU cycles for each vertex |
| Large, with two or three values | Three products with `dot3` | Two RGBA8 images |
| Small, with thin lines | A mean along the movement | None |
| A shine from the normal | One offset for the full image | None |

*Table 30.1. The last three methods change the images on a computer. The console does no work for them.*

For a mesh, the CPU reads the noise image itself. The first version used 2,250 cycles for each vertex. The fast version calculates with integers and does all vertices of a draw in one loop.

<!-- navigation -->

---

[← Water](29-water.md) · [Contents](README.md) · [Mist and particles →](31-mist-and-particles.md)
