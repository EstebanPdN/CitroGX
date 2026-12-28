# About this book

This book tells how the Nintendo 3DS draws a picture, and how to get more from it than its age suggests. It has three subjects: the PICA200 graphics processor, the CitroGX Engine, and the effects of two real games. It divides real frames into their draws and shows one draw at a time.

## Who can use it

You know C or C++, and you know what a vertex is. Experience with the 3DS is not necessary. Part I starts at the hardware. Read Part I first. Then use the other parts in any order.

## What the pictures show

The pictures come from three sources. This table gives them, and each caption names its source.

| Source | What it is |
|---|---|
| Twilight Princess | Frames from the memory of a New Nintendo 3DS. A model of the PICA200 draws them again. Thus the book can stop after a draw, remove a draw, or show a buffer that the screen does not show. |
| The Wind Waker | Captures of the 3DS port, and times from the console. |
| CitroGX scenes | Small scenes that the engine draws on a computer. Their source is in `examples/scenes`. You can run them and change them. |

*Table 0.1. The three sources of the pictures.*

The program `examples/effects` runs the CitroGX scenes. Its keys select the scene, the time of day, the layers and each effect.

Appendix F gives the error of the model for each frame. The book contains no game files.

## Words

The text obeys the rules of ASD-STE100 Issue 9, a standard for simple technical English. One word has one meaning. This table gives the words that you find on almost all pages. Appendix G has the full list.

| Word | Meaning |
|---|---|
| Picture | One full image of 400 × 240 pixels. |
| Step | One update of the game. The two games make 30 steps each second. |
| Record | The draws that the game asked for in one step. |
| List | The commands that the GPU reads. |
| Draw | One group of triangles with one state. |
| Pass | A draw that covers a full target. Effects use passes. |
| Target | The memory that a draw writes. |
| Pixel | One position of a target. |
| Texel | One position of a texture. |
| Stage | One of the six combiner stages. |
| Fragment | One pixel of one triangle, before the tests. |
| Screen | As a unit: 96,000 pixels, the area of the top LCD. |

*Table 0.2. The words of this book.*

A **note** at the side gives a fact that helps. The page is correct without it. A **caution** tells what can stop the console or make the picture incorrect.

## Numbers

Each number has a source. *Measured* means that a console gave the number. *Model* means that the software PICA200 of Chapter 20 gave it. A side note names the source if the number comes from other persons. Hexadecimal numbers start with 0x.

Colors go from 0 to 255 in memory and from 0 to 1 in equations. Depth is 1 at the near plane and 0 at the far plane. The engine uses this direction.

<!-- navigation -->

---

[Contents](README.md) · [One picture →](01-one-picture.md)
