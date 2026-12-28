# The cost of a picture

![Six columns on a plane. The columns of the figures and the shadows are the highest](img/open-10.svg)

**A draw costs time in six ways. This chapter gives a number for each one. The numbers come from 3,539 draws on a New Nintendo 3DS.**

A picture has 16.7 ms at 60 Hz and 33.3 ms at 30 Hz. The processor and the GPU each have this time, because they operate at the same time. This chapter is about the GPU.

## The formula

The engine can measure one draw at a time. It waits after each draw and reads the clock. This method gave the times of all draws in twelve frames of Twilight Princess. A model of the GPU counted the work of each draw. Six factors connect the work and the time, as [Figure 10.1](img/cost-formula.svg) shows.

![Six boxes with a plus sign between them. Each box holds a time and its unit](img/cost-formula.svg)

*Figure 10.1. The time of a draw. The last term counts the bytes that a cache of 32 lines must read from main memory.*

The formula gives 464 ms for all draws together. The console measured 484 ms. For half of the draws, the error is below 11.2 %.

One test shows that the factors are not special to one scene. The factors of eleven frames gave the times of the twelfth frame, for each of the twelve. The error was almost the same. The next table gives the factors in pixels.

| Work | Costs as much as |
|---|---:|
| One triangle | 27 pixels |
| One vertex with a program of 130 instructions | 49 pixels |
| One list | 11,000 pixels |
| 1 KB of texels from main memory | 232 pixels |

*Table 10.1. The same factors in pixels. One pixel costs 5.3 ns.*

> [!NOTE]
> The console waited after each draw, and the first term includes this wait. It is smaller in a game. Two terms agree with tests of the gc3ds project: 4.9 ns for a pixel and 1.5 ns for an instruction.

## What makes each type of draw slow

The next figure divides the time of each type of draw into the terms of the formula.

```parts % | Instructions and vertices | Triangles | Pixels | Texels | List
World              27 12 16 33 12
Figures            24 12 1 2 61
Shadows            7 12 4 0 76
Interface          1 1 12 6 80
Full screen        2 1 42 39 16
```

*Figure 10.2. The terms of each type of draw, in percent of its time.*

- **World.** A small number of draws, many pixels, large textures. Small textures and short programs help.
- **Figures.** A body has 60 to 100 small draws, because one draw can use only 20 matrices. The pixels cost almost nothing. Larger groups help.
- **Shadows.** The game draws each figure again into a small picture. The number of draws is the same, and the pixels are fewer.
- **Interface.** One rectangle for each draw. Put many letters in one draw.
- **Full screen.** Pixels and texels only. Make the buffer smaller.

## Where the time goes

The next figure adds the times of the draws in six frames. "Other" is bloom, water, particles, copies and the transfer to the screen.

```parts ms | Sky | World | Figures | Shadows | Interface | Other
Woods        3.1 4.2 15.6 11.3 1.1 3.6
Dusk         3.0 13.8 15.7 11.8 5.3 7.8
Castle       4.4 14.5 9.4 6.1 1.8 5.3
Spring       4.0 27.8 11.3 7.4 1.7 8.1
Village      4.6 12.1 17.2 9.6 1.7 12.6
Children     1.9 4.2 8.9 5.8 1.0 2.0
```

*Figure 10.3. Six frames of test versions of the Twilight Princess port, with a wait after each draw.*

## The most expensive draw

[Figure 10.4](img/tp-spring-large.jpg) shows the frame with the slowest draw of the twelve frames. It is the row of dark trees behind the wall.

![A horse and a person in shallow water in front of a wall and dark trees](img/tp-spring-large.jpg)

*Figure 10.4. The spring. The dark trees are one draw of 1,598 triangles. It uses 6.4 ms, more than one third of a picture at 60 Hz.*

The formula divides the time of this draw as follows:

```bars ms
Texels             2.82
Instructions       0.73
Pixels             0.42
Triangles          0.23
Vertices and list  0.12
```

*Figure 10.5. The terms of this draw. They give 4.3 ms of the 6.4 ms.*

The draw makes 79,446 pixels and keeps 14,219. Its two textures have 256 × 256 texels with 32 and 16 bits. They have no compression, and they are in main memory.

The trees are far away. But the first texture has only three levels, and the second one has a bias of −1. Thus adjacent pixels read texels that are three and five positions apart, and the cache cannot help. The GPU reads 2.3 MB for trees that cover one seventh of the screen.

Three changes correct such a draw: compress the textures, give them all their levels, and keep them in VRAM.

## The same place, four days later

Two frames show the area in front of the house of Link. Four days of work on the port are between them. The next table compares them.

| | 21 December | 25 December |
|---|---:|---:|
| Triangles | 20,903 | 23,286 |
| Pixels | 691,863 | 767,375 |
| Draws | 384 | 185 |
| Large textures in VRAM | 7 of 216 | 95 of 103 |
| Texels from main memory | 1.99 MB | 0.36 MB |
| GPU time, one draw at a time | 38.9 ms | 23.9 ms |

*Table 10.2. The triangles and the pixels are almost the same. The draws and the reads from memory are not.*

There were two changes. The texture cache of [Chapter 19](19-texture-cache.md) moved the textures to VRAM, and the port joined the small draws of each body. The pixels of the figures cost almost nothing. Thus their numbers show the second change alone, as this table gives:

| Figures only | 21 December | 25 December |
|---|---:|---:|
| Triangles | 8,881 | 12,717 |
| Draws | 174 | 78 |
| Triangles in the median draw | 23 | 104 |
| Instructions for each vertex | 133 | 87 |
| GPU time | 15.6 ms | 8.7 ms |

*Table 10.3. The second frame has 43 % more triangles in its figures and uses 44 % less time.*

## Rules

1. **Count the full layers.** The limit is 33 for 60 Hz with nothing else. A good scene has fewer than 8.
2. **Put many triangles in each draw.** Join all that has the same material.
3. **Compress each texture and use its small levels.** This gives the largest gain for the least work.
4. **Use the combiner stages.** Six stages cost the same as one. A second layer costs a full layer.
5. **Keep the vertex program short.** Remove light and texture matrices from a surface that does not use them.
6. **Do not draw what the camera cannot see.** A hidden triangle still costs its vertices. A layer with an opacity of 0 still costs its pixels.
7. **Measure on the console.** An emulator does not have these costs.

The function `costs()` prints the time of each draw of the next pictures. Use it before you change a scene, and use it again after the change.

```cpp include/citrogx/render.hpp
// Wait for submitted lists, then time each draw separately. Pass null to disable.
// Timed draws do not answer depth queries.
void costs(void (*line)(const char* line), unsigned pictures);
```

<!-- navigation -->

---

[← Copies](09-copies.md) · [Contents](README.md) · [The parts of the engine →](11-architecture.md)
