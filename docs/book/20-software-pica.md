# The software PICA200

![Four planes in a stack: a frame, its depth, its draws on each pixel and its triangles](img/open-20.svg)

**The repository has a PICA200 in 2,000 lines of C++. It draws the command lists of the engine on a computer, and it shows each value between two steps.**

## A console is a closed box

On the console, you see only the result. If a surface is black, you do not know which stage made it black. The chip cannot stop at a pixel, and it cannot give the values between two stages.

An emulator shows the picture, but its purpose is speed. It draws with the graphics card of the computer, thus a stage does not calculate with the integers of the chip.

The software PICA200 has a different purpose: it is slow, and it shows all. It reads the same words as the console and calculates each pixel in the same steps. All layer pictures in this book come from it.

## Draw on a computer

The folder `host` builds the engine for a computer. The files in `src` do not change. A small library replaces libctru: threads, memory and the queue of the GPU. This makes a picture of the cube:

```sh
cmake -S host -B build/host -G Ninja
cmake --build build/host
build/host/cube 3 cube.png 3
```

The program draws three steps and writes the last picture. The third value is the scale: each console pixel gets 3 × 3 samples. [Figure 20.1](img/software-steps.svg) shows the units of the program.

![Seven boxes in a row from the list to the blend. Three of them have a name below: onDraw, onTriangle, onFragment](img/software-steps.svg)

*Figure 20.1. A list goes through the same units as on the chip. A function of the program can look at three points.*

## How accurate it is

The strongest test is a frame of a real game. A test mode of the Twilight Princess port saved the command lists and the memory of twelve frames on a New Nintendo 3DS. It also saved the picture that the LCD showed. The software PICA200 drew the same lists, and [Figure 20.2](img/tp-check-difference.jpg) compares the two pictures.

| Console | Software PICA200 | Difference |
|---|---|---|
| ![Link and Rusl on a path in evening light, from the LCD](img/tp-check-console.jpg) | ![The same picture from the software PICA200](img/tp-check-software.jpg) | ![An almost white picture with thin dark strips on the ground](img/tp-check-difference.jpg) |

*Figure 20.2. One frame of 384 draws. White: no difference. Violet: 16 of 255 levels.*

The next table gives the difference for five of the twelve frames. [Appendix F](f-verification.md) shows all of them. The test erased the console picture from the memory first. Thus no console pixel could help.

| Frame | Draws | Mean difference | Pixels with 8 levels or less |
|---|---:|---:|---:|
| Dusk in the woods | 455 | 0.39 | 99.6 % |
| Woods | 384 | 0.59 | 99.6 % |
| Castle | 321 | 1.19 | 99.7 % |
| Spring | 361 | 1.18 | 99.3 % |
| Village | 473 | 1.43 | 95.9 % |

*Table 20.1. The difference to the LCD, in levels of 255.*

Some parts are accurate to the last bit. The blur passes of the twelve frames give the same bytes as the memory of the console.

## Rules of the chip, found in pictures

This method also finds how the chip operates. The level of a texture comes from the number of texels for each pixel. No document that we found tells how the PICA200 counts these texels. An older version of the software used the length of the change of `u` and `v` from one pixel to the next. The specification of OpenGL ES recommends this value. [Figure 20.3](img/tp-check-levels.jpg) shows the result on the ground: dark strips, and each strip is at the border of two levels.

Then we drew the twelve frames with eight other rules. One rule was better than the length in each frame. The level comes from the **largest** of the four changes, in a block of 2 × 2 pixels. The specification lets a chip use this simple value.[^1] [Chapter 6](06-textures.md) gives the formula.

[^1]: *OpenGL ES Common Profile Specification*, version 2.0.25, section 3.7.7. It also gives the limits of such a value. The largest change is the lower limit.

| Length of the change | Largest change |
|---|---|
| ![Dark strips on a light picture of the ground](img/tp-check-levels-before.jpg) | ![The same picture without the strips](img/tp-check-levels.jpg) |

*Figure 20.3. The difference to the console with two rules for the texture level. In the strips, the first rule selected an incorrect level.*

The sign of the difference gave two more rules. The software was lighter than the console in most frames:

- **A corner has a color of 8 bits.** The chip cuts the color of each corner to an integer. Then it mixes the three corners and removes the fraction again.
- **A mix of two levels loses light.** The weights of the two levels have a sum of 63 parts of 64.

We compared 39 formulas for the mix. The next figure gives the effect of the three rules.

```bars levels
Simple rules             1.28
Largest change           1.10
Corners of 8 bits        0.88
Mix with 63 parts        0.77
```

*Figure 20.4. The mean difference of the twelve frames. Each line adds one rule to the line above it.*

## Look into a picture

Three functions let your program see a frame. The next table gives them.

| Function | The program gets | Use it for |
|---|---|---|
| `onDraw` | All registers before a draw. A result of `false` omits the draw | One layer of the picture |
| `onTriangle` | Three vertices after the vertex program | Lines, front and back sides |
| `onFragment` | One pixel: depth, texels, the result of each stage, and its fate | All other pictures |

*Table 20.2. The three functions of `pica::Gpu`.*

The **fate** of a pixel tells which test stopped it: alpha, stencil, depth, or none. This is sufficient to count how many times the GPU calculates each pixel of the screen:

```cpp
std::vector<unsigned> times(240 * 400);
citrogx::host::gpu()->onFragment = [&](const pica::Fragment& f) {
    ++times[f.y * 240 + f.x]; // The target is on its side.
};
```

[Figure 20.5](img/tp-woods-overdraw.jpg) shows this count for a full frame, and two more pictures from the same functions.

| Draws on each pixel | Triangles | One color for each draw |
|---|---|---|
| ![A heat map of a forest. The leaves are the hottest areas](img/tp-woods-overdraw.jpg) | ![The triangles of the forest as lines](img/tp-woods-wire.jpg) | ![The forest with one flat color for each draw](img/tp-woods-draws.jpg) |

*Figure 20.5. One frame, three questions.*

## The faults that it reports

A chip with an incorrect list can stop, or it can show old data. The software gives a message:

- `missing()` gives the functions of the chip that the software does not have, if a list uses them. Then the picture can be incorrect.
- `broken()` gives the rules that a list or a transfer does not obey. The next table shows them.

| Rule | Effect on the console |
|---|---|
| The address of a texture is a multiple of 128. | The GPU stops. |
| The texture cache is empty before a new image. | The texels of the old image |
| The list flushes a target before a draw reads it. | Blocks with old pixels |
| The texture cache is empty after the memory of an image changes. | The old image |
| A transfer writes 64 × 64 pixels or more. | The GPU can stop. |

*Table 20.3. The rules of `broken()`. The software has no caches. Thus its picture is correct, and only the message shows the fault.*

This is important. The two games show all these faults on a console, and an emulator shows none of them.

## What it cannot tell

- **Time.** The software counts vertices, instructions, pixels and texels. [Chapter 10](10-cost.md) changes these numbers into milliseconds, but the result is an estimate. Only a console gives a time.
- **Stops.** A list can be correct and stop the GPU, as the room in [Chapter 19](19-texture-cache.md) shows.
- **All units.** The engine does not use fragment lighting, procedural textures, geometry programs, gas, shadow mode and linear fog. The software does not have them.

Thus a correct picture on the computer is a condition, and not a proof. Do the last test on a console.

## Sharp pictures for a book

The console has 400 × 240 pixels, and a printed page shows each one as a block. With a scale of 4, the software keeps 16 samples for each console pixel. The lists, the textures and the calculation do not change. Only the edges and the texels become finer.

Some targets must keep their size. A bloom target with 16 samples for each texel shows a different glow. The function `Memory::plain()` gives such a target one sample for each texel, as on the console.

## A test for each change

The same program tests the engine after each change. The file `tests/pictures.cpp` has 36 tests. Each one draws a small scene and compares pixels with a calculated result. Some tests examine one unit of the chip: a product, a filter weight, a texture format or a texture level. Other tests examine one part of the engine: the marks, the fog, the middle picture, the copies or the bloom.

```sh
cmake -S . -B build/tests -DCITROGX_HOST_TESTS=ON
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

The console does not clear its memory. Thus the memory of the software starts with random numbers, and a test finds a draw that reads old data.

Write a test when you find a fault. Then the fault cannot come back.

<!-- navigation -->

---

[← The texture cache](19-texture-cache.md) · [Contents](README.md) · [Fog →](21-fog.md)
