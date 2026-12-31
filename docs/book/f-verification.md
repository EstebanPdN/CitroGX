# Verification

![Two chequered planes, one above the other. One cell of each plane is red](img/open-f.svg)

**This appendix gives the source of the numbers, the error of the software PICA200 in twelve frames, and the tests of the engine.**

## The source of a number

The text uses five types of numbers, and this table shows how we got them.

| Number | Source | Accuracy |
|---|---|---|
| Time of a job | The clock of the console at the start of the job and at the interrupt | Measured. One job can have many draws. |
| Draws, vertices, instructions, pixels, texels | The software PICA200 counts them in the command lists of the console. | The same result each time |
| Time from the model | The formula of [Chapter 10](10-cost.md) | For half of the draws, the error is below 11.2 %. |
| Color of the LCD | The memory of the LCD after the frame | The bytes of the console |
| Color in a layer or in a stage | The software PICA200 draws the lists of the console. | Table F.2 gives the error. |

*Table F.1. The sources of the numbers in this book.*

The times come from a New Nintendo 3DS, unless the text names a different console.

## Twelve frames

A test mode of the Twilight Princess port saved these frames between November 24 and December 25, 2026. For each frame, the console wrote its command lists, its memory and the picture of the LCD to the memory card. The software PICA200 of [Chapter 20](20-software-pica.md) drew the lists again. [Figure F.1](img/tp-frame-woods.jpg) shows the LCD, and below it the difference.

| Dusk | Dusk, near | Woods | Woods, near |
|---|---|---|---|
| ![Rusl from the side at sunset, and a map of small differences](img/tp-frame-dusk.jpg) | ![The face of Rusl, and an almost white map](img/tp-frame-dusk-near.jpg) | ![Link and Rusl in front of a hedge, and an almost white map](img/tp-frame-woods.jpg) | ![The same place from a nearer camera](img/tp-frame-woods-near.jpg) |
| **Path** | **House of Link** | **Castle** | **Path at night** |
| ![Link on a path between cliffs](img/tp-frame-path.jpg) | ![Rusl, Link and the horse Epona at a house in a tree](img/tp-frame-house.jpg) | ![A wolf in front of a gate. The map is violet on the floor](img/tp-frame-castle.jpg) | ![Link on a dark path](img/tp-frame-path-night.jpg) |
| **Spring** | **Village** | **Children** | **Children, far** |
| ![Link on Epona at the water, with Ilia](img/tp-frame-spring.jpg) | ![A village from the back of a horse. The map is violet on the far mountains](img/tp-frame-village.jpg) | ![Link and two children on grass](img/tp-frame-children.jpg) | ![Link and three children, farther away](img/tp-frame-children-far.jpg) |

*Figure F.1. The LCD of the console and its difference to the software PICA200. White: 0. Violet: 16 levels. Black: 32. Red: 255.*

The next figure puts the 1,152,000 pixels of the twelve frames together.

```bars %
0 levels           41.1
1 or 2 levels      32.6
3 to 8 levels      25.6
9 to 32 levels     0.6
More than 32       0.1
```

*Figure F.2. The largest difference of a pixel in its three channels.*

The next table gives the numbers of each frame. A pixel is equal if its red, green and blue are equal. The last three columns count the pixels with a small difference in all channels.

| Frame | Draws | Mean difference | Equal | 2 levels or less | 8 levels or less |
|---|---:|---:|---:|---:|---:|
| Dusk | 455 | 0.39 | 73.3 % | 85.0 % | 99.6 % |
| Dusk, near | 398 | 0.30 | 74.4 % | 85.2 % | 99.9 % |
| Woods | 384 | 0.59 | 39.6 % | 79.8 % | 99.6 % |
| Woods, near | 363 | 0.63 | 37.7 % | 77.3 % | 99.6 % |
| Path | 383 | 0.88 | 24.5 % | 65.4 % | 99.5 % |
| House of Link | 260 | 0.54 | 52.0 % | 80.1 % | 99.7 % |
| Castle | 321 | 1.19 | 15.2 % | 66.6 % | 99.7 % |
| Path at night | 291 | 0.67 | 45.5 % | 73.9 % | 99.6 % |
| Spring | 361 | 1.18 | 16.2 % | 66.5 % | 99.3 % |
| Village | 473 | 1.43 | 14.5 % | 61.5 % | 95.9 % |
| Children | 188 | 0.65 | 56.5 % | 72.5 % | 99.5 % |
| Children, far | 189 | 0.84 | 43.8 % | 69.9 % | 99.2 % |

*Table F.2. The error of the software PICA200, in levels of 255. The mean of the twelve frames is 0.77.*

## The differences that stay

We know the source of some differences:

- **Single pixels at the edge of a triangle.** The chip decides if a triangle covers the center of a pixel. The software makes a different decision for a small number of centers.
- **A dark spot near the feet of Link.** This is the same fault in the shadow map. One texel of the map covers many pixels of the ground.
- **Small differences on the ground.** Many materials multiply a color by 4 in the last stages. Then an error of one level becomes four levels.

One difference has no explanation. The mountains behind the village are 6 to 17 levels lighter in the software than on the console.

## The time of the twelve frames

The test mode measures each draw. For this purpose it sends almost each draw as a job of its own. Thus a frame uses more time than in the game, as this table shows.

| Frame | Version of the port | Jobs in the game | GPU in the game | GPU in the test mode |
|---|---|---:|---:|---:|
| Dusk | December 21 | 14 | 35.3 ms | 57.3 ms |
| Dusk, near | December 21 | 16 | 22.1 ms | 44.5 ms |
| Woods | December 21 | 13 | 20.1 ms | 38.9 ms |
| Woods, near | December 21 | 13 | 19.3 ms | 37.1 ms |
| Path | December 21 | 15 | 27.5 ms | 45.1 ms |
| House of Link | November 24 | 9 | 35.4 ms | 43.4 ms |
| Castle | November 24 | 10 | 32.3 ms | 41.6 ms |
| Path at night | November 25 | 11 | 59.5 ms | 58.5 ms |
| Spring | November 25 | 11 | 56.0 ms | 60.2 ms |
| Village | November 25 | 13 | 43.0 ms | 57.6 ms |
| Children | December 25 | 18 | 20.1 ms | 20.3 ms |
| Children, far | December 25 | 18 | 23.4 ms | 23.9 ms |

*Table F.3. The version of December 25 makes two pictures for each step. For its two frames, the time in the game is the time of the two pictures.*

The times of single draws in this book come from the last column. Use them to compare two draws, and not to calculate the time of a game.

## The tests of the engine

The repository has 62 automatic test programs. The tests make their data, and they use no file of a game. This table gives the groups.

| Group | Programs | What it checks | Where it runs |
|---|---:|---|---|
| Formats and words | 2 | The memory of a step, the matrices, the texture formats and the words of the registers | On a computer, and the first one also on a 3DS |
| Vertex programs | 1 | The paths through the programs, and programs with a fault | On a computer |
| Pictures | 5 | The rules of the chip, the draws of the engine, the two screens, the layers and the Nintendo 64 draws | In the software PICA200 |
| Light and shape | 4 | Normals, bounds of shadows, open edges and thin bands | On a computer |
| `CitroGX::HD` | 32 | The maps, the lamps, the visibility and the command lists | On a computer |
| Parts for other consoles | 18 | The arithmetic, the tiles, the sound, the scripts and the converters | On a computer, and some also on a 3DS |

*Table F.4. All 62 programs passed in version 1.1. The program for pictures has 36 tests, and the program for formats has 54.*

The same programs also run with a check of each memory access. Five examples run on a computer, and 21 programs run in Azahar. The page [CitroGX 1.1 validation](../validation.md) gives the result of each one.

These tests have a limit. The examples did not run on a console. The ports have their own copies of the renderer, and those copies ran on a New Nintendo 3DS.

## Before you publish a game

This table gives the last checks for a game with this engine.

| Check | Correct result |
|---|---|
| Draw each scene on a computer. | `missing()` and `broken()` are empty. |
| Compare the pictures with the pictures of the last version. | `compare()` finds no pixel above your limit. |
| Read `numbers()` in the scene with the most draws. | `lost` and `crooked` are 0. |
| Read the peaks in the same scene. | `peakGpuMs` and `peakBuildMs` are below 16.7 ms for 60 pictures each second, or below 33.3 ms for 30. |
| Go through all scenes two times. | `freeBytes` is the same after the two tours. |
| Push HOME in this scene, and go back to the game. Then close and open the lid. | The game continues, and `stopped()` is false. |
| Cut from one camera to a different one. | The middle picture does not show a wall. |
| Do these checks on a console, and not only on a computer. | The results are the same. |

*Table F.5. The checks for a game.*

<!-- navigation -->

---

[← Functions](e-functions.md) · [Contents](README.md) · [Words →](g-words.md)
