# Vertices

![Corners of a model and the lines between them](img/open-04.svg)

**A vertex program moves each corner of a model to the screen. It is the only part of the GPU that runs your code. Thus it does more than move corners.**

The PICA200 has four vertex processors. Each one runs the same small program for one vertex at a time. The program reads up to 12 attributes and 96 constants. It writes a position, a color and three texture coordinates.

## Attributes

An **attribute** is one group of numbers in a vertex. The engine uses five. This table gives them.

| Slot | Content | Type in memory |
|---|---|---|
| 0 | Position | 3 floats |
| 1 | Normal and matrix number, or movement | 4 signed shorts |
| 2 | First texture coordinate | 2 shorts or 2 floats |
| 3 | Second and third texture coordinate | 2 or 4 shorts or floats |
| 4 | Color | 4 bytes |

*Table 4.1. The vertex of the engine. A model stores only the slots that its material reads.*

An integer of 8 or 16 bits stays an integer in the program. A color byte of 255 becomes 255.0. The program multiplies it by 1/255, and it multiplies a normal of 16384 by 1/16384.

An attribute can also be constant for the draw. The engine uses this for a slot that the model does not have. An absent color is white, and it uses no memory.

> [!NOTE]
> Each attribute costs time. The gc3ds project measured 6.7 million triangles each second with three attributes and 3.7 million with four.

## Constants

The program has 96 constants of four numbers. The engine gives 60 of them to matrices. A matrix that turns and moves has three rows. Thus one draw can use 20 matrices. This table gives all constants.

| Constants | Content |
|---|---|
| 0 to 59 | 20 matrices from the model to the camera |
| 60 to 63 | Projection |
| 64 to 72 | Three rows for each texture unit |
| 73 | Fog |
| 74 to 78 | Vertex color |
| 79 to 82 | Two lights |
| 83 to 95 | Channel selection, movement, fixed numbers |

*Table 4.2. The 96 constants of `scene.v.pica`.*

A body with 40 bones has more than 20 matrices. The converter divides it into groups, and each group is one draw. [Figure 20.5](img/tp-woods-draws.jpg) shows the result.

![The woods in flat colors. Each tree type has one color. The two men have many colors.](img/tp-woods-draws.jpg)

*Figure 4.1. Each color is one draw. All trees of one type are one draw. Link has 110 draws, because his model has small groups of matrices from the GameCube.*

## The program

The program of the engine has 230 lines. Each part has one purpose. This part moves the vertex:

```asm src/shaders/scene.v.pica
    mad r0.xyz, normal, movement.x, r0
    mova a0.x, normal.w
    dp4 r1.x, palette[a0.x + 0], r0
    dp4 r1.y, palette[a0.x + 1], r0
    dp4 r1.z, palette[a0.x + 2], r0
    mov r1.w, k.y
    dp4 r8.x, projection[0], r1
    dp4 r8.y, projection[1], r1
    dp4 r8.z, projection[2], r1
    dp4 r8.w, projection[3], r1
```

The first line adds the movement of particles for the pictures between two steps. The second line reads the number of the matrix from the fourth part of the normal. A normal has three parts, thus this number uses no attribute of its own. Three products give the position in front of the camera. Four more products give the position on the screen. [Figure 4.2](img/vertex-program.svg) shows this part and the parts after it.

![Six boxes in a row, from the position to the texture coordinates](img/vertex-program.svg)

*Figure 4.2. The parts of the program. Constants of type bool enable and disable the parts with dashed edges.*

The program calculates the lights for each vertex, and the GPU spreads the result across the triangle. The hardware also has a unit for light at each pixel. [Chapter 23](23-vertex-light.md) compares the two.

## Rules that stop the GPU

Obey these rules. If you do not, the GPU stops or draws nothing.

- Write each part of each output one time. Not zero times and not two times.
- Do not put two `mova` instructions together. Put a `nop` between them.
- Do not end two `if` blocks at the same instruction. Put a `nop` between the two ends.
- Do not read two constants in one instruction. The assembler does not accept `add r0, c1, c2`.
- Do not send a number that is not finite.

The assembler does not find the first three faults. The build of the engine finds them. The file `tools/pica_shader_paths.py` goes through all paths of each program, with each bool on and off, and stops the build at a fault.

## A float with 24 bits

The GPU stores each number of the program in 24 bits.

```bits
23      sign
22-16   exponent      # The power of two plus 63.
15-0    fraction      # 16 bits after the first 1.
```

*Figure 4.3. The float of the PICA200.*

The fraction has 16 bits, thus a number has five correct digits. At 40,000 units from the origin of the world, the step between two numbers is 0.5 units. The figure of a person at this position shakes when the camera moves.

The processor has 24 bits of fraction. The engine subtracts the position of the camera there. The GPU gets small numbers near the camera, where the player looks.

A small error can also change a color. The engine sends 1/255 to the program. In 24 bits this number becomes a small quantity less. The product 255 × 1/255 is then 0.99999, and the GPU cuts it to 254. All white surfaces were one level too dark. The correction adds a quarter of a level:

```cpp src/material.cpp
    constexpr float kQuarter = 0.25f / 255;
    ...
        row(R_Low)[c] = low + kQuarter;
```

A test found this fault, not an eye. [Chapter 20](20-software-pica.md) shows the method.

## The cost

A vertex costs time in three steps: the read of its attributes, the program, and the write of the result. Three rules decrease the cost.

- **Use indices.** The GPU keeps the last results. If an index points to one of them, the program does not run again. A grid in a good sequence is 2.7 times faster than the same grid in a random sequence.[^1]
- **Disable parts.** If a surface has no light, the program does not calculate the normal and the light.
- **Remove what the camera does not see.** The engine tests a box around each group of 96 triangles. [Chapter 16](16-painter.md) shows the test.

[^1]: Measured by gc3ds on a New Nintendo 2DS XL: 10.05 million triangles each second against 3.73 million.

<!-- navigation -->

---

[← Command lists](03-command-lists.md) · [Contents](README.md) · [Triangles →](05-triangles.md)
