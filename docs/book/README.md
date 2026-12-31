<p align="center">
  <img src="../images/book.webp" width="100%" alt="The cover of the book and four pages">
</p>

# Developer manual

**How the Nintendo 3DS draws a picture, and how to get more from it than its age suggests.**

[Download the 1.0 PDF](https://github.com/EstebanPdN/CitroGX/releases/download/v1.0/CitroGX-Engine-1.0.pdf) · [About this book](00-about.md) · [The repository](../../README.md)

## Part I. The machine

What the console can do, and how many pixels it can do it to.

| | Chapter | Subject |
|---:|:---|:---|
| 1 | [One picture](01-one-picture.md) | A 3DS shows 60 pictures each second. |
| 2 | [Memory](02-memory.md) | The GPU reads physical memory without the cache of the processor. |
| 3 | [Command lists](03-command-lists.md) | The GPU has registers, not functions. |
| 4 | [Vertices](04-vertices.md) | A vertex program moves each corner of a model to the screen. |
| 5 | [Triangles](05-triangles.md) | The rasterizer changes three corners into pixels. |
| 6 | [Textures](06-textures.md) | A texture gives each pixel a color from memory. |
| 7 | [Combiners](07-combiners.md) | A combiner stage gets three colors, does one operation and gives one color. |
| 8 | [Tests and blending](08-tests.md) | After the combiners, a pixel must go through three tests. |
| 9 | [Copies](09-copies.md) | An effect reads the picture that is already there. |
| 10 | [The cost of a picture](10-cost.md) | A draw costs time in six ways. |

| Continues | Guide | Subject |
|---:|:---|:---|
| 3 | [Ordered quads](quads.md) | Sprites and text in the order of the game, once for each eye. |
| 3 | [Tiles and sprites of SNES](snes.md) | Each operation of the source console and its native replacement. |
| 3 | [Nintendo DS](../ds.md) | Two engines, two screens and their sound. |
| 3 | [Game Boy Advance](../gba.md) | Tiles, windows, blends and objects, with [compiled scripts](../gba-flow.md). |
| 10 | [Lua 5.0 on the 3DS](../lua50-aot.md) | Compiled control flow and [callbacks](../lua50-host.md), when scripts use the time of the processor. |

## Part II. The engine

How a recorded scene becomes a command list and a picture.

| | Chapter | Subject |
|---:|:---|:---|
| 11 | [The parts of the engine](11-architecture.md) | The engine has two threads. |
| 12 | [The first triangle](12-first-triangle.md) | This program draws one triangle with a color at each corner. |
| 13 | [A cube with depth](13-cube.md) | A cube must have a camera, a depth test and a texture. |
| 14 | [Materials](14-materials.md) | A material makes the color of a pixel from images, light and constants. |
| 15 | [The native format](15-native-format.md) | A model file has the same layout as the memory of the GPU. |
| 16 | [The painter](16-painter.md) | The painter reads the record of a step and writes a command list. |
| 17 | [The device](17-device.md) | The GPU does one job at a time. |
| 18 | [Two pictures for each step](18-two-pictures.md) | A game with 30 steps each second can show 60 pictures. |
| 19 | [The texture cache](19-texture-cache.md) | Textures come from a file into linear memory, but the GPU reads them faster from VRAM. |
| 20 | [The software PICA200](20-software-pica.md) | The repository has a PICA200 in 2,000 lines of C++. |

| Continues | Guide | Subject |
|---:|:---|:---|
| 11 | [Choose a renderer](../techniques.md) | Which renderer and which method agree with the data of a game. |
| 15 | [Nintendo 64 models](../../tools/n64/README.md) | Convert the lists of a game on a computer and draw them with `n64::draw()`. |
| 20 | [Validation](../validation.md) | What each test of version 1.1 checked, and what a console must still show. |

## Part III. The effects

How six combiner stages make light, water, shadow and glow.

| | Chapter | Subject |
|---:|:---|:---|
| 21 | [Fog](21-fog.md) | Fog mixes the color of a surface with the color of the air. |
| 22 | [Toon light](22-toon-light.md) | A toon surface has one light side, one dark side and a hard border. |
| 23 | [Vertex light](23-vertex-light.md) | The vertex program calculates the light at each corner, and the GPU interpolates the result. |
| 24 | [Marks](24-marks.md) | Each pixel has eight bits that have no color. |
| 25 | [Shadows](25-shadows.md) | A shadow is the outline of a body from the direction of the light. |
| 26 | [Bloom](26-bloom.md) | Bright pixels give light to the pixels around them. |
| 27 | [Occlusion](27-occlusion.md) | A corner gets less light than an open surface. |
| 28 | [Depth of field](28-depth-of-field.md) | A lens keeps one distance sharp. |
| 29 | [Water](29-water.md) | Water has almost no color. |
| 30 | [Refraction](30-refraction.md) | Hot air, glass and water move the picture behind them. |
| 31 | [Mist and particles](31-mist-and-particles.md) | A particle is a small picture in the air. |
| 32 | [The interface](32-interface.md) | The interface covers a small part of the screen, but it has many rectangles. |

| Continues | Guide | Subject |
|---:|:---|:---|
| 23 | [Normals for painted meshes](../normals.md) | Give directional light to a model that has only colors. |
| 25 | [Stable directional shadows](../shadows.md) | Bounds of the casters, two maps and the change between them. |

## Part IV. The games

Real frames, one draw at a time.

| | Chapter | Subject |
|---:|:---|:---|
| 33 | [The woods in layers](33-woods.md) | The frame of Figure 1.1 has 384 draws. |
| 34 | [Drawn and seen](34-drawn-and-seen.md) | A group of draws can cost 12 ms and change no pixel. |
| 35 | [A stronger sun](35-stronger-sun.md) | The Wind Waker port has a second look for the New Nintendo 3DS: the HD mode. |
| 36 | [Faults and their causes](36-failures.md) | The port of Twilight Princess had 31 faults that a player can see. |

| Continues | Guide | Subject |
|---:|:---|:---|
| 34 | [Doom](../doom/README.md) | Walls, floors and sprites as native polygons. |

## Appendices. Reference

Registers, formats, functions and words.

| | Chapter | Subject |
|---:|:---|:---|
| A | [Registers](a-registers.md) | Each table of this appendix is one unit of the GPU. |
| B | [Combiner](b-combiner.md) | This appendix gives the bits of the combiner registers, the ten functions as pictures, and stages for operations that the chip does not have. |
| C | [Formats](c-formats.md) | This appendix gives the bits of each texture, target, vertex and number that the GPU reads. |
| D | [From GX to PICA200](d-gx-to-pica.md) | GX is the graphics library of the GameCube. |
| E | [Functions](e-functions.md) | This appendix gives the functions of the scene renderer. |
| F | [Verification](f-verification.md) | This appendix gives the source of the numbers, the error of the software PICA200 in twelve frames, and the tests of the engine. |
| G | [Words](g-words.md) | One word has one meaning in this book. |
| H | [Sources](h-sources.md) | These are the documents, talks and projects that helped to make this book. |

| Continues | Guide | Subject |
|---:|:---|:---|
| D | [GX calls](../gx.md) | The replacement of each function, with its [states](../gx-state.md) and [geometry](../gx-geometry.md). |
| D | [SNES operations](snes-equivalents.md) | The full index, with the 44 destinations of the Super FX chip. |
| D | [Doom operations](../doom/operations.md) | The full index of the drawing functions. |

[Credits](z-credits.md)
