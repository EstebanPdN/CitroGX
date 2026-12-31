# Faults and their causes

![A board of tiles. Eight red tiles are broken off and show a dark hole](img/open-36.svg)

**The port of Twilight Princess had 31 faults that a player can see. This chapter shows how to find a fault, and which rules of the chip can cause one.**

## A correct picture is not a proof

Midna had a face in the emulator. On the console, she had dark pieces and white holes, as [Figure 36.1](img/tp-face-emulator.jpg) shows.

| Emulator | Console | Console, after the correction |
|---|---|---|
| ![The face of Midna, with an orange eye and an open mouth](img/tp-face-emulator.jpg) | ![The same face in torn dark and blue strips. The neck is white](img/tp-face-console.jpg) | ![The full face again, from a small distance](img/tp-face-corrected.jpg) |

*Figure 36.1. The first two pictures show the same moment.*

Each vertex of the face started with 12 bytes without data. The emulator ignored them. The console gave most vertices the normal and the coordinates of a different vertex. No message came. The correction moved the 12 bytes to the end of the vertex.

A test on the console is thus a part of the work, and not the last step of it.

## Where the causes are

The next table puts the 31 faults into five groups.

| Cause | Faults | Example |
|---|---:|---|
| The program | 16 | Some lights of a scene are not in the list |
| A limit of the chip | 6 | One image cannot move the coordinates of a different image |
| The data | 4 | A small copy of an image loses its thin lines |
| A rule of the chip | 4 | Empty bytes at the start of a vertex |
| Not found | 1 | The edge of a statue has a small difference |

*Table 36.1. The faults from the notes of the port.*

Half of the faults were in the program. Look there first. Only four came from a rule of the chip.

## One question first

Start each search with the same steps. Save the command lists, the memory and the LCD picture of one frame. Draw the frame again with the software PICA200 of [Chapter 20](20-software-pica.md). Then [Figure 36.2](img/find-fault.svg) gives the next step.

![A question between two paths. Yes goes to the list and the game. No goes to the chip and the software](img/find-fault.svg)

*Figure 36.2. If the software shows the fault, you can find the cause without the console.*

## Ask the pixel

An older version of a scene in this book had a fault too. The keeper had red marks on the chin, and the front of the scarf was not there. [Figure 36.3](img/cg-search-fault.jpg) shows the search.

| 1. The fault | 2. The draw of the red pixel |
|---|---|
| ![The keeper with red pieces at the two sides of the neck and a red line on the chin](img/cg-search-fault.jpg) | ![Only the keeper has color. The sea, the grass and the tower are pale](img/cg-search-draw.jpg) |
| **3. The triangles of the scarf** | **4. After the correction** |
| ![A ring of thin lines around the neck. Most lines at the front are red](img/cg-search-sides.jpg) | ![The keeper with a full red scarf below the chin](img/cg-search-result.jpg) |

*Figure 36.3. Red lines: the triangles with their back to the camera. The GPU does not draw them.*

The software PICA200 can tell which triangle wrote a pixel:

```cpp
unsigned draw = 0, triangle = 0, foundDraw = 0, foundTriangle = 0;
gpu->onDraw = [&](const pica::Gpu&) {
    return ++draw, triangle = 0, true;
};
gpu->onTriangle = [&](const pica::Vertex (&)[3]) { ++triangle; };
gpu->onFragment = [&](const pica::Fragment& f) {
    if (f.x == x && f.y == y && f.fate == pica::Fate::Written) {
        foundDraw = draw, foundTriangle = triangle;
    }
};
```

The answer for the red pixel was draw 33 of 37 and triangle 2,017 of 6,584. This triangle is on the far side of the scarf. The near side had its back to the camera, thus the GPU removed it. The function for tubes made its corners in the opposite direction. The cause was one minus sign.

## Divide the frame

On the console, you cannot ask a pixel. But you can draw a part of the frame. Draw only the first half of the list. If the fault is there, it is in this half. If not, it is in the other one. [Figure 36.4](img/search-halves.svg) shows this search for the scarf.

![Two groups of bars. In each bar, the dark part is half as long as in the bar above it](img/search-halves.svg)

*Figure 36.4. Seventeen pictures find one triangle of 38,546.*

One line in the game is sufficient, and the D-Pad can change the limit:

```cpp
if (++number > limit) return; // Before each draw
```

Nine pictures are sufficient for a frame with 388 draws. Do not omit a draw that makes a target, because a later draw can read this target.

Then examine the draw. Give it a flat red color first. If the fault does not become red, you have a different draw. Then add one input at a time: the light, the first image, the second image. The fault comes back with its cause.

## Brown soil

In a village of Twilight Princess, the soil between the grass was brown and had hard edges. [Figure 36.5](img/tp-soil-before.jpg) compares it with the Mac version of the port.

| Before | After |
|---|---|
| ![Link in tall yellow grass. The ground at the right is dark brown](img/tp-soil-before.jpg) | ![The same view. The ground at the right is yellow and green](img/tp-soil-after.jpg) |
| ![The difference is white on the ground and at the edges of the grass](img/tp-soil-before-far.jpg) | ![The ground is black. The grass, the map and the buttons stay white](img/tp-soil-after-far.jpg) |

*Figure 36.5. Below: the difference, × 4. The console has the map and some buttons on its lower screen.*

The words in the list gave the correct color, and the console showed a different one. The answer to the question was thus "no". The stage of the soil mixes two images, and the vertex color is the share.

The port then sent a test to the console: 9,728 squares, each with different inputs and functions. The next table gives the result.

| Inputs of a stage after stage 0 | Squares | Incorrect color |
|---|---:|---:|
| Three from the vertex color and the images | 1,620 | 1,613 |
| Two or fewer of them | 7,798 | 0 |

*Table 36.2. The other 310 squares use a function that has no calculated result.*

The chip reads only two of these inputs. It uses the result of the stage before, and not the third one. Stage 0 does not have this limit. The converter puts such a mix into stage 0, and the number of stages stays the same.

## Streaks on a bridge

A long bridge had a good floor far away and long streaks near the camera, as [Figure 36.6](img/tp-streaks-before.jpg) shows.

| Before | After |
|---|---|
| ![Link on a bridge. The floor near the camera has only long light and brown lines](img/tp-streaks-before.jpg) | ![The same bridge. The floor has flat stones up to the camera](img/tp-streaks-after.jpg) |

*Figure 36.6. The two pictures show different moments.*

The chip counts the texels of a level with 16 bits. After texel 32,768, the coordinate does not change, and all pixels read the same column. An image of 256 texels can thus repeat 128 times. The next level has half as many texels, and it is correct. Thus you see the fault only near the camera.

The image repeats, thus a triangle can use a different repeat and show the same texels. A converter can subtract an integer from the coordinates of all three corners:

```math
u' = u - \left\lfloor \min(u_0, u_1, u_2) \right\rfloor
```

Fourteen models of the game had coordinates after the last texel. The software PICA200 has this rule too, and a test examines it.

## Spikes on far trees

On one hill, each tree of the far shore had a spike on its top. [Figure 36.7](img/tp-spikes-before.jpg) shows a part of the picture.

| Before | After |
|---|---|
| ![Dark trees behind a lake. Thin spikes go up from the trees](img/tp-spikes-before.jpg) | ![The same trees with round tops](img/tp-spikes-after.jpg) |

*Figure 36.7. A part of 200 × 90 pixels. The fault changes 4 % of the full picture.*

The shape of a tree is larger than its image. Above the image, the unit repeats the last row, and this row is empty. But in a copy with an eighth of the size, the top of the tree touches the last row. The row is not empty there, thus the tree continues up as a line. For the 31 models with this fault, the unit reads only level 0.

## Three faults in the program

[Figure 36.8](img/tp-grass-white.jpg) shows three faults that have no connection with the chip.

| White grass | A second shadow | Black plants |
|---|---|---|
| ![Link behind tall grass that is fully white](img/tp-grass-white.jpg) | ![Link from the back. A dark shape of the head and the sword is behind him](img/tp-shadow-second.jpg) | ![Black plants in green water](img/tp-seaweed-black.jpg) |

*Figure 36.8. Three captures of the console before the correction.*

- **White grass.** A comparison in the program was incorrect. The compiler used this to remove a part of the code. The color of the plants never went into the list.
- **A second shadow.** The shadow was on the two sides of a rock wall. From behind the wall, its far side was in the air. The correction draws only the front side.
- **Black plants.** All plants got the light of the first one, and this plant was not in the light of the lamp. The correction gives each vertex its own light.

The search for the black plants shows why the red color is important. The first test changed eight values, and the picture stayed the same. The values belonged to a different plant.

## Small tests for the console

The Wind Waker port started with six test pictures. The program draws them, reads the LCD picture and compares points with known colors. [Figure 36.9](img/ww-test-stripes.jpg) shows one of them.

| First run: 37 of 45 points | Second run: 45 of 45 points |
|---|---|
| ![Color squares on gray. The second square has strips of an old picture](img/ww-test-stripes.jpg) | ![The same squares. All have four clean colors](img/ww-test-correct.jpg) |

*Figure 36.9. The emulator got 45 points in the first run.*

The second square is a full copy. The unit can go from tiles to tiles only if it makes the picture half as large. For a full copy, use the job for bytes.

Then the full game started, and the islands were in pieces. [Figure 36.10](img/ww-shapes-outset-first.jpg) shows two of the positions.

| First run | After the correction |
|---|---|
| ![A rope bridge. A large brown shape and a black bar cover the sky](img/ww-shapes-outset-first.jpg) | ![The same bridge below a blue sea with green islands](img/ww-shapes-outset.jpg) |
| ![Link behind a large flat gray wall in a dark forest](img/ww-shapes-haven-first.jpg) | ![Link on grass between large trees](img/ww-shapes-haven.jpg) |

*Figure 36.10. Link, the text and the hearts were correct from the start. The emulator showed no fault.*

The port made a list of ideas and did a test for each one. This table shows the sequence.

| Idea | Test | Result |
|---|---|---|
| The files have errors | Read a file back from the console and compare the bytes | The same bytes |
| The list is incorrect | Examine 18 lists from the console | No fault |
| The data is still in the cache of the processor | Flush all data | The fault stays |
| Which objects are correct? | Compare the vertex formats | Only the objects with normals |

*Table 36.3. The last idea was a question about the correct objects.*

A mesh without normals gets a fixed value for this input. The program wrote the value one time for each picture. But the value does not last. After a mesh with normals, the data of its last vertex stays there. The cliffs then used the matrix of an arm of Link. Write the fixed values again after each change of the vertex format.

## Rules that stop the GPU

Some faults do not make an incorrect picture. The GPU stops, and you must start the console again. In the Wind Waker port, nine images had an incorrect address. The emulator drew them, and the console stopped. The next table collects the rules of this book.

| Rule | Chapter |
|---|---|
| The size of a list is a multiple of 16 bytes, and its last command is the end | [3](03-command-lists.md) |
| Each part of each output of a vertex program gets one value, and only one | [4](04-vertices.md) |
| Two `mova` instructions do not follow each other | [4](04-vertices.md) |
| All numbers for the GPU are finite | [4](04-vertices.md) |
| The stride of a vertex is the sum of its parts | [4](04-vertices.md) |
| The address of an image is a multiple of 128 | [2](02-memory.md) |
| A picture of 240 × 400 does not go to half its size with a transfer | [9](09-copies.md) |
| A transfer writes 64 × 64 pixels or more | [9](09-copies.md) |
| Images with four bits for each texel stay in linear memory | [19](19-texture-cache.md) |
| No memory goes back to the program before the last job that reads it | [17](17-device.md) |

*Table 36.4. We do not know the cause of the rule for four bits.*

> [!CAUTION]
> Do the first test of a new list with a small program. If the console stops, only a small number of commands can be the cause.

## Before and after

[Figure 36.11](img/faults-alike.svg) measures 15 corrections. Each capture has a reference: the same moment on a Mac.

![A chart with 15 rows. Each row has a red point at the left and a violet point at the right](img/faults-alike.svg)

*Figure 36.11. A pixel agrees if no channel differs by more than 16 levels. In the rows with a star, one of the pictures shows a different moment or pose.*

Use a count and also your eyes. Nobody saw that the boulder had no shadow, but a comparison of 58 pictures found it. The spikes on the trees are only 3 % of the pixels, but a player sees them immediately.

The console is the same before and after. Only the commands are different.

<!-- navigation -->

---

[← A stronger sun](35-stronger-sun.md) · [Contents](README.md) · [Registers →](a-registers.md)
