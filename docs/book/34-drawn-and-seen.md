# Drawn and seen

![Four pictures in a stack: dusk, castle, spring and village](img/open-34.svg)

**A group of draws can cost 12 ms and change no pixel. This chapter compares what the GPU draws with what the player sees, in four frames of Twilight Princess.**

To find the pixels of a group, run the command lists two times in a software PICA200. The first run has all draws, and the second run does not have the group. The pixels that are different are the pixels that the player sees. As in [Chapter 33](33-woods.md), the console measured each draw alone.

## Dusk: a shadow without a floor

[Figure 34.1](img/tp-dusk-step-far.jpg) shows the frame in six steps.

| 1. Far trunks | 2. Far leaves | 3. Rocks |
|---|---|---|
| ![Flat brown shapes of rocks and trunks in front of a white sky](img/tp-dusk-step-far.jpg) | ![Many layers of pale leaves cover the sky](img/tp-dusk-step-leaves.jpg) | ![Two dark rocks at the left and right sides](img/tp-dusk-step-rocks.jpg) |
| **4. Near trees** | **5. Rusl** | **6. Link, light and text** |
| ![Dark leaves cover the upper part](img/tp-dusk-step-trees.jpg) | ![Rusl with a sword on his back, in warm light](img/tp-dusk-step-rusl.jpg) | ![The same view with black bars and two lines of text](img/tp-dusk-step-final.jpg) |

*Figure 34.1. 455 draws, 57.3 ms.*

The camera is low and looks at Rusl. Thus the picture shows no floor and no water. The next table gives the most expensive groups.

| Group | Draws | GPU time | Pixels that the player sees |
|---|---:|---:|---:|
| Shadows | 162 | 11.9 ms | 0 |
| Link | 109 | 10.4 ms | 6,203 |
| Rusl | 52 | 5.3 ms | 26,443 |
| Far leaves | 1 | 4.9 ms | 2,809 |
| Near trees | 8 | 4.2 ms | 23,419 |
| Water | 3 | 3.9 ms | 0 |
| Sky | 12 | 3.1 ms | 278 |
| Near rocks | 7 | 1.1 ms | 34,164 |

*Table 34.1. The screen has 96,000 pixels. The time of the water includes two copies of the picture.*

The program draws the two men into a shadow map. But the ground that gets this shadow is below the picture. The water has the same fault: two copies and two large draws prepare it, and no pixel of it is in the view. Also, 100 of the 109 draws of Link are beside the picture ([Chapter 16](16-painter.md)).

These draws without a result cost 25 ms of this test. In the game, the draws share their lists, and the formula gives 10 of the 35 ms. The correction is a sequence of tests on the CPU:

1. Compare the box of each floor part that can get a shadow with the view.
2. If no part is in the view, do not draw the map.
3. Do the same for each copy: find a draw in the view that reads it.

The far leaves have a different fault. They are one draw, and it writes as many pixels as the screen has. Then the rocks, the trees and Rusl cover 97 % of them, as [Figure 34.2](img/tp-dusk-leaves-drawn.jpg) shows.

| Drawn | Seen |
|---|---|
| ![Layers of pale leaves over the full picture](img/tp-dusk-leaves-drawn.jpg) | ![Only a small number of spots with leaves](img/tp-dusk-leaves-seen.jpg) |

*Figure 34.2. The far leaves of step 2, and the part of them in the final picture.*

## Castle: a building behind a wall

The gate of the castle is the second frame. [Figure 34.3](img/tp-castle-step-walls.jpg) shows its steps.

| 1. Walls | 2. Floor | 3. Castle and hills |
|---|---|---|
| ![A stone gate and its walls in front of a brown sky](img/tp-castle-step-walls.jpg) | ![The same gate with a blue stone floor](img/tp-castle-step-floor.jpg) | ![Stairs, chains and the castle behind the gate](img/tp-castle-step-castle.jpg) |
| **4. Persons and dust** | **5. Bloom** | **6. Interface** |
| ![Midna on the wolf, three hearts and their shadows](img/tp-castle-step-persons.jpg) | ![The same view in yellow and green light](img/tp-castle-step-filter.jpg) | ![The final picture with the interface](img/tp-castle-step-final.jpg) |

*Figure 34.3. 321 draws, 41.6 ms.*

The third step adds the castle. The gate shows only a small part of it, as [Figure 34.4](img/tp-castle-drawn.jpg) shows.

| Drawn | Seen |
|---|---|
| ![A castle wall with towers, a pillar and the dark ground below](img/tp-castle-drawn.jpg) | ![Two chains, a wooden gate and the stones of the arch](img/tp-castle-seen.jpg) |

*Figure 34.4. The 11 draws of the castle.*

The walls are in the depth buffer before the castle, but they save almost nothing. The vertex program runs for all 8,992 vertices before the depth test can stop a pixel. The formula gives 3.1 ms for the instructions and only 0.6 ms for the pixels. The next table compares the castle with other groups.

| Group | Draws | GPU time | Pixels that the player sees |
|---|---:|---:|---:|
| Floor | 1 | 1.0 ms | 52,617 |
| Second floor layer | 2 | 0.7 ms | 43,850 |
| Walls | 6 | 2.2 ms | 26,708 |
| Castle | 11 | 5.8 ms | 5,695 |
| Midna and the wolf | 76 | 8.2 ms | 2,682 |
| Shadows | 75 | 6.1 ms | 2,080 |
| Hills | 2 | 1.6 ms | 669 |
| Two meshes beside the view | 2 | 2.3 ms | 0 |

*Table 34.2. The floor is the good example: one draw, 236 triangles and more than half of the screen.*

A wall helps only if the program knows it. Divide a large building into parts, and give each part a box. Then store one list for each area of the world. It contains only the parts that a person in this area can see. The GPU gets no other part.

The second floor layer is a different image of stones on the same triangles. The vertex alpha gives its strength. A second layer hides the pattern that a small image makes on a large floor, and it costs only 0.7 ms.

## Spring: images that are too large

The third frame shows Link, Ilia and Epona in shallow water. [Figure 34.5](img/tp-spring-step-wall.jpg) shows its steps.

| 1. Wall and floor | 2. Trunks | 3. Far rocks |
|---|---|---|
| ![A stone wall and a floor below an orange sky](img/tp-spring-step-wall.jpg) | ![Trees without leaves behind the wall](img/tp-spring-step-trunks.jpg) | ![A yellow rock wall behind the trees](img/tp-spring-step-rocks.jpg) |
| **4. Leaves** | **5. Persons** | **6. Water, bloom, interface** |
| ![Dark leaves cover the sky](img/tp-spring-step-leaves.jpg) | ![Link on Epona, and Ilia, with their shadows](img/tp-spring-step-persons.jpg) | ![The final picture with white lines on the water](img/tp-spring-step-final.jpg) |

*Figure 34.5. 361 draws, 60.2 ms. Chapter 29 shows the steps of the water.*

The far trees cost 8.0 ms. Here the fault is not a wall in front of them. The player sees 77 % of the pixels that they write, as [Figure 34.6](img/tp-spring-trees-drawn.jpg) shows.

| Drawn | Seen |
|---|---|
| ![Dark trees and yellow grass on violet](img/tp-spring-trees-drawn.jpg) | ![Almost the same trees. The grass in the middle is not there](img/tp-spring-trees-seen.jpg) |

*Figure 34.6. The far trees of the spring.*

The time goes into the memory. The images have no compression and only a small number of levels, and they are not in VRAM ([Chapter 10](10-cost.md)). The next table shows that all other expensive groups have a different cause.

| Group | Draws | GPU time | Pixels that the player sees | Cause |
|---|---:|---:|---:|---|
| Link, Ilia and Epona | 90 | 11.3 ms | 2,751 | Lists and vertices |
| Far trees | 3 | 8.0 ms | 12,074 | Memory |
| Shadows | 84 | 7.4 ms | 592 | Lists and vertices |
| Near leaves | 4 | 6.1 ms | 10,740 | Memory |
| Sky | 7 | 4.0 ms | 232 | Pixels |
| Floor | 1 | 1.3 ms | 45,973 | — |

*Table 34.3. One millisecond gives 35,000 pixels of the floor, or 80 pixels of the shadows.*

## Village: persons near and far

The last frame has 473 draws, and most of them are persons. [Figure 34.7](img/tp-village-persons.jpg) gives each group a color.

![A gray village. A violet horse with a red rider, three orange persons, three small blue persons and green flowers](img/tp-village-persons.jpg)

*Figure 34.7. Epona is violet, Link is red, three villagers are orange, and the far persons are blue.*

The next table shows that the size on the screen does not change the cost.

| Object | Draws | Vertices | GPU time | Pixels that the player sees |
|---|---:|---:|---:|---:|
| Epona | 9 | 1,998 | 1.8 ms | 3,462 |
| Link | 50 | 4,196 | 5.5 ms | 513 |
| Three villagers | 47 | 4,203 | 5.9 ms | 626 |
| Four far persons | 46 | 4,684 | 5.8 ms | 101 |

*Table 34.4. One of the far persons is almost fully transparent, and the figure does not show it.*

Epona is one body with large parts, thus nine draws are sufficient. A far person has the same model as a near person: 15 draws and some 2,000 vertices for the height of 14 pixels. [Figure 34.8](img/tp-far-lcd.jpg) shows three of them.

| On the LCD | Without the scene | One color for each draw |
|---|---|---|
| ![Large pixels. Two small figures are difficult to see](img/tp-far-lcd.jpg) | ![Two persons, and one more that is almost transparent](img/tp-far-alone.jpg) | ![The three persons in many small areas of color](img/tp-far-draws.jpg) |

*Figure 34.8. The person with the sword has an opacity of 16 %. It costs 2.4 ms and changes 34 pixels.*

The game makes a far person more and more transparent. But an opacity of 16 % costs the same as an opacity of 100 %. A second model solves this: one image, one draw and 300 vertices for each person that is less than 30 pixels high. The formula gives 0.2 ms for such a model.

## Cost and result

[Figure 34.9](img/cost-seen.svg) puts the groups of five frames in one chart. A good group is at the lower right: many pixels for a short time.

![A chart with 56 points. The people and their shadows are at the top, the grounds are at the lower right](img/cost-seen.svg)

*Figure 34.9. Each point is one group of draws. The first column has the groups without a pixel in the picture.*

Start your work at the upper left. The next table gives the question for each type of fault.

| Question | Correction | Example |
|---|---|---|
| Does a draw in the view read this target? | Do not make the target | Shadows and water of Dusk |
| Is the box of the part in the view? | Do not send the part | Link in Dusk |
| Can a person in this area see the part? | Store a list of parts for each area | The castle |
| Is the object less than 30 pixels high? | Use a second model with one draw | The far persons |
| Do adjacent pixels read adjacent texels? | Give the image all its levels | The trees of the spring |

*Table 34.5. Ask the questions in this order. The first three remove the full cost of a group.*

<!-- navigation -->

---

[← The woods in layers](33-woods.md) · [Contents](README.md) · [A stronger sun →](35-stronger-sun.md)
