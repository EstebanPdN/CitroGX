# Combiner

![Six blocks in the shape of a stair. The highest one is red.](img/open-b.svg)

**This appendix gives the bits of the combiner registers, the ten functions as pictures, and stages for operations that the chip does not have.**

## The path through a stage

A stage reads three operands: a, b and c. [Figure B.1](img/stage-path.svg) shows the path of the numbers. The red path is a real stage of the engine: image 0 × vertex color × 4.

![Ten sources at the left. Lines go through three operands, one function and a scale to the result.](img/stage-path.svg)

*Figure B.1. One stage. The number of each source is the value that the register contains.*

## The registers of a stage

Each stage has five registers. The first one is at 0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0 or 0x0F8. This table gives the bits of the two halves.

| Register | Contents | Red, green and blue | Alpha |
|---|---|---|---|
| + 0 | Source of a, b and c | Bits 0-3, 4-7, 8-11 | Bits 16-19, 20-23, 24-27 |
| + 1 | Operand of a, b and c | Bits 0-3, 4-7, 8-11 | Bits 12-14, 16-18, 20-22 |
| + 2 | Function | Bits 0-3 | Bits 16-19 |
| + 3 | Constant color | r 0-7, g 8-15, b 16-23 | Bits 24-31 |
| + 4 | Scale. 0: × 1, 1: × 2, 2: × 4 | Bits 0-1 | Bits 16-17 |

*Table B.1. The five registers of a stage.*

The next table gives the codes of the sources with their names in the engine.

| Code | Source | Name in the engine |
|---|---|---|
| 0 | Color of the vertex program | `Raster` |
| 1, 2 | Primary and secondary color of the light unit | — |
| 3, 4, 5 | Images 0, 1 and 2 | `Image0`, `Image1`, `Image2` |
| 6 | Procedural texture | — |
| 13 | Buffer | `Kept`, or `Start` before the first change |
| 14 | Constant color of the stage | `Fixed` |
| 15 | Result of the stage before. In stage 0, this is the third source. | `Before` |

*Table B.2. The sources.*

An operand selects one part of its source. The next table gives the codes. An odd code is the inverse of the code before it.

| Value | Code for the color | Code for alpha | In the engine |
|---|---:|---:|---|
| The color | 0 | — | The name alone |
| 1 − color | 1 | — | `inverse(a)` |
| Alpha, 1 − alpha | 2, 3 | 0, 1 | `alphaOf(a)` |
| Red, 1 − red | 4, 5 | 2, 3 | `redOf(a)` |
| Green, 1 − green | 8, 9 | 4, 5 | `greenOf(a)` |
| Blue, 1 − blue | 12, 13 | 6, 7 | `blueOf(a)` |

*Table B.3. The operands. The color uses the selected part for red, green and blue.*

## The functions as pictures

[Figure B.2](img/cg-function-replace.jpg) shows each function for all values of a and b. a increases to the right, and b increases to the top. Dark is 0 and white is 255. A red line shows where the result stops at 0 or 255.

Function 9 has no red line, but it has a limit. The sum stops at 255 before the multiplication. Thus the half at the top right has only one color.

The dot product reads each channel as a number from −1 to 1. It adds the products of the three channels. Function 6 writes the result to red, green and blue. Function 7 also writes it to alpha. `hand.hpp` has no name for these two functions.

| 0 Replace: a | 1 Modulate: a · b | 2 Add: a + b | 3 Add signed: a + b − 128 | 5 Subtract: a − b |
|---|---|---|---|---|
| ![Vertical bands](img/cg-function-replace.jpg) | ![Curves around the top right corner](img/cg-function-modulate.jpg) | ![Diagonal bands and a white half](img/cg-function-add.jpg) | ![Diagonal bands between two red lines](img/cg-function-signed.jpg) | ![A dark half and diagonal bands](img/cg-function-subtract.jpg) |
| **4 Interpolate: a · c + b · (1 − c)** | **8 Multiply, then add: a · b + c** | **9 Add, then multiply: (a + b) · c** | **6, 7 Dot product** | **1 Modulate, scale 4** |
| ![Bands with a small slope](img/cg-function-interpolate.jpg) | ![Curves that start at a violet](img/cg-function-multiply-add.jpg) | ![Diagonal bands and one flat half](img/cg-function-add-multiply.jpg) | ![Two bright corners, opposite each other](img/cg-function-dot.jpg) | ![Curves with a large white area](img/cg-function-gain.jpg) |

*Figure B.2. The functions with their codes, from the software PICA200. Each band is 32 values wide. c is 64 for the codes 4 and 8, and 128 for the code 9.*

## The buffer and the fog

Register 0x0E0 controls the buffer and the fog. The next figure gives its bits.

```bits
31-17   —                 # Not used.
16      invert            # Reads the fog table with 1 − depth.
15-12   buffer, alpha     # Stages 0 to 3 write alpha.
11-8    buffer, color     # Stages 0 to 3 write the color.
7-4     —                 # Not used.
3       gas               # The type of density for the gas mode.
2-0     mode              # 0: none. 1: linear fog. 5: fog from a table. 7: gas.
```

*Figure B.3. The register 0x0E0.*

The fog of the engine is a texture and one stage. The mode stays at 0, and all fog curves are possible in one frame. [Chapter 21](21-fog.md) shows this method.

## One stage in the list

This is the red path of [Figure B.1](img/stage-path.svg) in code. The compiler makes the values of the five registers.

```cpp
constexpr auto skin = look({
    {fourfold(times(Image0, Raster)), keep(Fixed), Full},
});
```

The list contains these six words for the stage:

```
0eee0003 804f00c0 00000000 00000001 ffffffff 00000002
```

The second word is the header. It writes five registers from 0x0C0. The next table decodes the values.

| Register | Value | Meaning |
|---|---|---|
| 0x0C0 | 0x0EEE0003 | Color: a is source 3, b and c are source 0. Alpha: all three are source 14. |
| 0x0C1 | 0x00000000 | All operands are the color, or alpha for the alpha half |
| 0x0C2 | 0x00000001 | Color: function 1, a · b. Alpha: function 0, a. |
| 0x0C3 | 0xFFFFFFFF | The constant is white with alpha 255 |
| 0x0C4 | 0x00000002 | Color: scale 4. Alpha: scale 1. |

*Table B.4. The five values of the stage.*

## Operations that the chip does not have

Two or three stages can make other operations. In this table, a and b are operands, and each line of code is one stage. The code shows only the color half.

| Result | Stages |
|---|---|
| The lower of a and b | `subtract(a, b)`, `subtract(a, Before)` |
| The higher of a and b | `subtract(a, b)`, `add(Before, b)` |
| The difference without a sign | `subtract(a, b)` to the buffer, `subtract(b, a)`, `add(Before, Kept)` |
| 255 if a > b, or else 0 | `fourfold(subtract(a, b))`, three times `fourfold(keep(Before))` |
| a + b − 255 | `subtract(a, inverse(b))` |
| Screen: 1 − (1 − a) · (1 − b) | `times(inverse(a), inverse(b))`, `keep(inverse(Before))` |
| A color between two colors | `times(gray, Fixed)`, `add(Before, Fixed)` with the slope and the start as constants |
| The brightness of a color | `times(redOf(a), redOf(Fixed))`, `timesAdd(greenOf(a), greenOf(Fixed), Before)`, `timesAdd(blueOf(a), blueOf(Fixed), Before)` |

*Table B.5. Operations from more than one stage. The test `stagesGiveOtherOperations` compares the first six with their formulas for 1,500 pairs of values.*

The higher of two values adds two lights and does not become white. The lower of two shadows keeps the darkest one. A compare with a fixed value cuts a gray texture into two areas, for example for the edge of a flame.

<!-- navigation -->

---

[← Registers](a-registers.md) · [Contents](README.md) · [Formats →](c-formats.md)
