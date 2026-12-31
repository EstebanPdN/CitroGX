# Registers

![A lying plate with 32 tiles. Two tiles are tall and red.](img/open-a.svg)

**Each table of this appendix is one unit of the GPU. The names come from `gpu/registers.h` of libctru, without the prefix `GPUREG_`. The last column tells when the engine writes the register.**

## How to read the tables

Bit 0 is the lowest bit. A number with a decimal part is a float24 if the table does not give a different format. [Chapter 3](03-command-lists.md) shows how a list writes a register, and [Chapter 4](04-vertices.md) gives the number formats.

The last column has five values. *Frame* is one time for each picture. *Target* is each change of target. *List* is the end of each list. *Draw* is a draw that changes the value. A line (—) shows that the scene renderer does not write the register.

An asterisk (\*) marks five registers that have no name in libctru. Their names and functions come from the wiki 3dbrew, and this project did no test of them. [Figure A.1](img/register-cells.svg) puts all 768 registers on one map.

![A grid of 768 small squares. The rows for textures, stages and output have the most red squares.](img/register-cells.svg)

*Figure A.1. The registers by number. Red squares change between draws. The palest squares have no known function.*

The engine writes 185 registers, and 87 of them can change between two draws. It does not use the light unit, because its light comes from the vertex program. It also does not use the geometry program and the procedural texture.

## Lists

The next table gives the registers that control the list.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x010 | `FINALIZE` | The value 0x12345678 ends the list. The GPU then sends the interrupt P3D. | List |
| 0x238, 0x239 | `CMDBUF_SIZE0`, `1` | The size of the two list buffers, divided by 8 | — |
| 0x23A, 0x23B | `CMDBUF_ADDR0`, `1` | The physical address of the two buffers, divided by 8 | — |
| 0x23C, 0x23D | `CMDBUF_JUMP0`, `1` | A write continues in buffer 0 or 1 | — |

*Table A.1. The list.*

## Triangles

The rasterizer reads the registers of this table. They change the triangles after the vertex program and before the pixels.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x040 | `FACECULLING_CONFIG` | Bits 0-1. 0: keep all triangles. 1: remove counterclockwise triangles. 2: remove clockwise triangles. | Draw |
| 0x041, 0x043 | `VIEWPORT_WIDTH`, `_HEIGHT` | Half of the size | Target |
| 0x042, 0x044 | `VIEWPORT_INVW`, `_INVH` | 2 / size as a float31, moved one bit to the left | Target |
| 0x047 | `FRAGOP_CLIP` | Bit 0 starts the clip plane | Frame |
| 0x048-0x04B | `FRAGOP_CLIP_DATA0-3` | The clip plane: x, y, z, w | — |
| 0x04C \* | `DEPTHMAP_TRANSFORM_ENABLE` | 1: the GPU uses the two registers below. 0: depth = −z / w. The two are equal for the values of the engine. | — |
| 0x04D, 0x04E | `DEPTHMAP_SCALE`, `_OFFSET` | Depth = scale × z / w + offset. The engine writes −1 and 0. | Frame |
| 0x04F | `SH_OUTMAP_TOTAL` | Bits 0-2: the number of outputs of the vertex program | Frame |
| 0x050-0x056 | `SH_OUTMAP_O0-O6` | The use of each output. One byte for each of its four parts. | Frame |
| 0x058 \* | `FLAT_SHADING` | Bit 0: a triangle has only the color of its last vertex | — |
| 0x060 \* | `RASTER_PIXEL_MASK` | Bits 8-9. 0: all pixels. 1: pixels with even x. 2: pixels with even x and odd y. | — |
| 0x061 | `EARLYDEPTH_FUNC` | Bits 0-1: the function of the early depth test. 0: ≥, 1: >, 2: ≤, 3: < | Frame |
| 0x062, 0x118 | `EARLYDEPTH_TEST1`, `2` | Bit 0 starts the early depth test. The engine keeps it off. | Frame |
| 0x063 | `EARLYDEPTH_CLEAR` | Bit 0 clears the memory of the early depth test | List |
| 0x064 | `SH_OUTATTR_MODE` | Bit 0: the units calculate the texture level. Without it, they use level 0 and the filter for near texels. libctru writes 1 if the program gives texture coordinates. | Frame |
| 0x065 | `SCISSORTEST_MODE` | 0: off. 1: do not draw in the box. 3: draw only in the box. | Target |
| 0x066, 0x067 | `SCISSORTEST_POS`, `_DIM` | The first and the last pixel of the box. x in bits 0-9, y in bits 16-25. | Target |
| 0x068 | `VIEWPORT_XY` | The lower left corner. x in bits 0-9, y in bits 16-25. | Target |
| 0x06A | `EARLYDEPTH_DATA` | Bits 0-23: the value of the early depth clear | Frame |
| 0x06D | `DEPTHMAP_ENABLE` | 1: the depth from 0x04D and 0x04E (Z mode). 0: the GPU multiplies this depth by w (W mode). | Frame |
| 0x06E | `RENDERBUF_DIM` | The same value as register 0x11E | Target |
| 0x06F | `SH_OUTATTR_CLOCK` | One bit for each group of outputs that the program gives | Frame |

*Table A.2. The rasterizer. The program file of libctru supplies the registers 0x04F to 0x056, 0x064 and 0x06F.*

An output has four parts, and each part has one number in the registers `SH_OUTMAP`. This table gives the numbers. The last column gives the bit of the output in register 0x06F.

| Number | Output | Bit in 0x06F |
|---|---|---|
| 0x00-0x03 | Position x, y, z, w | 0, for z |
| 0x04-0x07 | Normal as a quaternion x, y, z, w | 24 |
| 0x08-0x0B | Color r, g, b, a | 1 |
| 0x0C, 0x0D | Coordinate 0: u, v | 8 |
| 0x0E, 0x0F | Coordinate 1: u, v | 9 |
| 0x10 | Coordinate 0: w, for cube and shadow textures | 16 |
| 0x12-0x14 | View vector x, y, z | 24 |
| 0x16, 0x17 | Coordinate 2: u, v | 10 |
| 0x1F | The part has no use | — |

*Table A.3. The numbers of the outputs.*

## Texture units

The three image units have the same registers at three positions. This table gives them together. [Appendix C](c-formats.md) gives the format codes.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x080 | `TEXUNIT_CONFIG` | Bits 0-2: units 0, 1, 2 on. Bits 8-9: the coordinate of unit 3. Bit 10: unit 3 on. Bit 12: always 1. Bit 13: unit 2 uses coordinate 1. Bit 16: clear the texture cache. | Draw |
| 0x081, 0x091, 0x099 | `TEXUNITn_BORDER_COLOR` | The color around the image, with r in bits 0-7 | Draw |
| 0x082, 0x092, 0x09A | `TEXUNITn_DIM` | Height in bits 0-10, width in bits 16-26 | Draw |
| 0x083, 0x093, 0x09B | `TEXUNITn_PARAM` | Bits 1 and 2: linear filter for near and far texels. Bit 5: format ETC1. Bits 8-10: wrap of t. Bits 12-14: wrap of s. Bit 24: linear between levels. Bits 28-30: the type of unit 0. | Draw |
| 0x084, 0x094, 0x09C | `TEXUNITn_LOD` | Bits 0-12: level bias, signed, with 8 bits after the point. Bits 16-19: the last level. Bits 24-27: the first level. | Draw |
| 0x085, 0x095, 0x09D | `TEXUNITn_ADDR` | The physical address, divided by 8 | Draw |
| 0x086-0x08A | `TEXUNIT0_ADDR2-6` | The addresses of the other five faces of a cube | — |
| 0x08B | `TEXUNIT0_SHADOW` | For shadow textures. Bit 0: no division by w. Bits 1-23: depth bias. | Frame |
| 0x08E, 0x096, 0x09E | `TEXUNITn_TYPE` | Bits 0-3: the format code | Draw |
| 0x0A8-0x0AD | `TEXUNIT3_PROCTEX0-5` | The functions of the procedural texture | — |
| 0x0AF, 0x0B0-0x0B7 | `PROCTEX_LUT`, `_DATA0-7` | The number of a table and its data | — |

*Table A.4. The texture units. Wrap values: 0 clamps to the edge, 1 gives the border color, 2 repeats, 3 repeats with a mirror.*

## Stages and fog

The six stages have five registers each. This table gives their positions, and [Appendix B](b-combiner.md) gives their bits.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x0C0 + 8 *n* | `TEXENVn_SOURCE` to `_SCALE` | Stages 0 to 3: source, operand, function, constant and scale | Draw |
| 0x0F0, 0x0F8 | `TEXENV4_`, `TEXENV5_` | The same five registers for stages 4 and 5 | Draw |
| 0x0E0 | `TEXENV_UPDATE_BUFFER` | Bits 0-2: 0 no fog, 1 linear fog \*, 5 fog with a table, 7 gas. Bits 8-11 and 12-15: stages 0 to 3 write the buffer color and alpha. Bit 16: read the fog table with 1 − depth. | Draw |
| 0x0E1 | `FOG_COLOR` | The color of the fog, with r in bits 0-7 | Frame |
| 0x0E2, 0x0E3 \* | `FOG_LINEAR_SLOPE`, `_OFFSET` | For linear fog: share of the picture = slope × depth + offset. Signed, with 11 bits after the point. | — |
| 0x0E4, 0x0E5 | `GAS_ATTENUATION`, `_ACCMAX` | Two values of the gas mode | — |
| 0x0E6 | `FOG_LUT_INDEX` | The first entry that the next write changes, 0 to 127 | — |
| 0x0E8-0x0EF | `FOG_LUT_DATA0-7` | Entries of the fog table. Bits 13-23: value. Bits 0-12: difference to the next value, signed. | — |
| 0x0FD | `TEXENV_BUFFER_COLOR` | The color of the buffer before stage 0 | Draw |

*Table A.5. The combiner and the fog.*

## Light unit

No other unit has more registers than the light unit. The engine keeps it off. This table gives only the groups.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x08F | `LIGHTING_ENABLE0` | Bit 0: light unit on | Frame |
| 0x140-0x1BF | `LIGHT0_` to `LIGHT7_` | 16 registers for each of the eight lights: colors, direction or position, spot direction, distance | — |
| 0x1C0 | `LIGHTING_AMBIENT` | The global ambient color | — |
| 0x1C2-0x1C4 | `LIGHTING_NUM_LIGHTS`, `CONFIG0`, `1` | The number of lights minus 1. The tables and the shadows in use. | — |
| 0x1C5, 0x1C8-0x1CF | `LIGHTING_LUT_INDEX`, `_DATA0-7` | The number of a table and its data | — |
| 0x1C6 | `LIGHTING_ENABLE1` | Bit 0: light unit off | Frame |
| 0x1D0-0x1D2 | `LIGHTING_LUTINPUT_` | The angle that each table uses, and its scale | — |
| 0x1D9 | `LIGHTING_LIGHT_PERMUTATION` | The sequence of the lights in use | — |

*Table A.6. The light unit.*

## Tests, blend and target

These registers apply to the pixels after the last stage. [Chapter 8](08-tests.md) shows their sequence. The next table gives the bits.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x100 | `COLOR_OPERATION` | Bits 0-1: 0 color, 1 gas, 3 shadow. Bit 8: 1 blend, 0 logic operation. The engine also writes 0xE4 to bits 16-23, as citro3d does. | Draw |
| 0x101 | `BLEND_FUNC` | Bits 0-2 and 8-10: equation for color and alpha. Bits 16-19, 20-23: factors of the new and the old color. Bits 24-27, 28-31: factors of alpha. | Draw |
| 0x102 | `LOGIC_OP` | Bits 0-3: one of 16 operations | Draw |
| 0x103 | `BLEND_COLOR` | The constant color of the blend factors | Draw |
| 0x104 | `FRAGOP_ALPHA_TEST` | Bit 0: on. Bits 4-6: function. Bits 8-15: the value for the compare. | Draw |
| 0x105 | `STENCIL_TEST` | Bit 0: on. Bits 4-6: function. Bits 8-15: write mask. Bits 16-23: reference. Bits 24-31: read mask. | Draw |
| 0x106 | `STENCIL_OP` | Bits 0-2: stencil test fails. Bits 4-6: depth test fails. Bits 8-10: the two pass. | Draw |
| 0x107 | `DEPTH_COLOR_MASK` | Bit 0: depth test on. Bits 4-6: function. Bits 8-11: write r, g, b, a. Bit 12: write depth. | Draw |
| 0x110 | `FRAMEBUFFER_INVALIDATE` | 1: empty the caches of color and depth | Target |
| 0x111 | `FRAMEBUFFER_FLUSH` | 1: write the caches to memory | Target |
| 0x112, 0x113 | `COLORBUFFER_READ`, `_WRITE` | 0: no access. 15: access to the color. | Draw |
| 0x114, 0x115 | `DEPTHBUFFER_READ`, `_WRITE` | 0: no access. Bit 0: stencil. Bit 1: depth. | Draw |
| 0x116 | `DEPTHBUFFER_FORMAT` | 0: 16 bits. 2: 24 bits. 3: 24 bits and 8 stencil bits. | Frame |
| 0x117 | `COLORBUFFER_FORMAT` | Bits 0-1: 0 for 16-bit pixels, 2 for 32-bit pixels. Bits 16-18: the format code. | Target |
| 0x11B | `FRAMEBUFFER_BLOCK32` | 0: tiles of 8 × 8 pixels. 1: tiles of 32 × 32 pixels. | Frame |
| 0x11C, 0x11D | `DEPTHBUFFER_LOC`, `COLORBUFFER_LOC` | The physical address, divided by 8 | Target |
| 0x11E | `FRAMEBUFFER_DIM` | Bits 0-10: width. Bits 12-21: height minus 1. Bit 24: always 1. | Target |
| 0x120-0x125 | `GAS_` | The light and the color table of the gas mode | — |
| 0x126 | `GAS_DELTAZ_DEPTH` | Bits 24-25: the depth function of the gas mode | Frame |
| 0x130 | `FRAGOP_SHADOW` | Two 16-bit floats for the soft edge of shadow maps | Frame |

*Table A.7. Tests, blend and target.*

The functions of the alpha, stencil and depth tests have the same numbers. The next table gives them, together with the codes of the blend unit and of the stencil operations.

| Code | Test function | Stencil operation | Blend equation | Blend factor |
|---|---|---|---|---|
| 0 | Never | Keep | Add | 0 |
| 1 | Always | 0 | New − old | 1 |
| 2 | = | Reference | Old − new | New color |
| 3 | ≠ | + 1, stops at 255 | Minimum | 1 − new color |
| 4 | < | − 1, stops at 0 | Maximum | Old color |
| 5 | ≤ | Invert the bits | — | 1 − old color |
| 6 | > | + 1, continues at 0 | — | New alpha |
| 7 | ≥ | − 1, continues at 255 | — | 1 − new alpha |
| 8, 9 | — | — | — | Old alpha, 1 − old alpha |
| 10, 11 | — | — | — | Constant color, 1 − constant color |
| 12, 13 | — | — | — | Constant alpha, 1 − constant alpha |
| 14 | — | — | — | The lower of new alpha and 1 − old alpha |

*Table A.8. The codes of the tests and of the blend unit.*

## Vertices and draws

The next table gives the registers that find the vertices and start a draw.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x200 | `ATTRIBBUFFERS_LOC` | The base address of vertices and indices, divided by 8 | Frame |
| 0x201, 0x202 | `ATTRIBBUFFERS_FORMAT_` | Four bits for each of 12 attributes: type and number of parts minus 1. In 0x202, bits 16-27 mark the attributes with a fixed value, and bits 28-31 give the number of attributes minus 1. | Draw |
| 0x203 + 3 *n* | `ATTRIBBUFFERn_OFFSET` | The position of buffer *n* after the base address | Draw |
| 0x204 + 3 *n* | `ATTRIBBUFFERn_CONFIG1` | The attributes in one vertex, four bits for each. The first is in bits 0-3. | Draw |
| 0x205 + 3 *n* | `ATTRIBBUFFERn_CONFIG2` | Bits 0-15: attributes 9 to 12. Bits 16-23: bytes from vertex to vertex. Bits 28-31: the number of attributes in the buffer. | Draw |
| 0x227 | `INDEXBUFFER_CONFIG` | Bits 0-27: the position after the base address. Bit 31: 1 for 16-bit indices, 0 for 8-bit indices. | Draw |
| 0x228 | `NUMVERTICES` | The number of vertices or indices | Draw |
| 0x229 | `GEOSTAGE_CONFIG` | Bits 0-1: 2 if there is a geometry program. Bit 8: 1 for a list of triangles with indices. | Draw |
| 0x22A | `VERTEX_OFFSET` | The first vertex | Draw |
| 0x22D | `POST_VERTEX_CACHE_NUM` | The size of the cache after the vertex program | — |
| 0x22E, 0x22F | `DRAWARRAYS`, `DRAWELEMENTS` | 1 starts a draw without or with indices | Draw |
| 0x231 | `VTX_FUNC` | 1 clears the cache after the vertex program | Draw |
| 0x232 | `FIXEDATTRIB_INDEX` | The attribute that gets a fixed value. 15 sends vertices from the list. | Draw |
| 0x233-0x235 | `FIXEDATTRIB_DATA0-2` | Four float24 numbers in three words: w, z, y, x | Draw |
| 0x242 | `VSH_NUM_ATTR` | The number of attributes minus 1 | Frame |
| 0x244 | `VSH_COM_MODE` | 1: the geometry program has its own registers | Frame |
| 0x245 | `START_DRAW_FUNC0` | 0 before a draw and 1 after a draw | Draw |
| 0x24A, 0x251 | `VSH_OUTMAP_TOTAL1`, `2` | The number of outputs minus 1 | Frame |
| 0x252, 0x254 | `GSH_MISC0`, `1` | Two values for the geometry program | Frame |
| 0x253 | `GEOSTAGE_CONFIG2` | Bit 0: 1 during a draw without indices. Bit 8: 1 for a list of triangles with indices. | Draw |
| 0x25E | `PRIMITIVE_CONFIG` | Bits 0-3: the number of outputs minus 1. Bits 8-9: 0 list, 1 strip, 2 fan, 3 list with indices or geometry program. | Draw |
| 0x25F | `RESTART_PRIMITIVE` | 1 starts a new strip or fan | Draw |

*Table A.9. Vertices and draws. Types of attributes: 0 signed byte, 1 byte, 2 signed 16-bit number, 3 float.*

## Programs

The vertex program and the geometry program have the same registers at two positions. The next table gives those of the vertex program. For the geometry program, subtract 0x30 from the number.

| Register | Name | Contents | Engine |
|---|---|---|---|
| 0x2B0 | `VSH_BOOLUNIFORM` | Bits 0-15: the switches b0 to b15. Bits 16-31: 0x7FFF. | Draw |
| 0x2B1-0x2B4 | `VSH_INTUNIFORM_I0-I3` | The loop counters. Bits 0-7: count minus 1. Bits 8-15: start. Bits 16-23: step. | Frame |
| 0x2B9 | `VSH_INPUTBUFFER_CONFIG` | Bits 0-3: the number of inputs minus 1. Bits 24-31: 0xA0. | Frame |
| 0x2BA | `VSH_ENTRYPOINT` | Bits 0-15: the first instruction. Bits 16-31: 0x7FFF. | Draw |
| 0x2BB, 0x2BC | `VSH_ATTRIBUTES_PERMUTATION_` | The input register of each attribute, four bits for each | Frame |
| 0x2BD | `VSH_OUTMAP_MASK` | One bit for each output register in use | Frame |
| 0x2BF | `VSH_CODETRANSFER_END` | A write ends the load of a program | Frame |
| 0x2C0 | `VSH_FLOATUNIFORM_CONFIG` | Bits 0-7: the first constant that the next write changes. Bit 31: 1 for 32-bit floats, 0 for float24. | Draw |
| 0x2C1-0x2C8 | `VSH_FLOATUNIFORM_DATA` | The parts of the constants in the sequence w, z, y, x | Draw |
| 0x2CB | `VSH_CODETRANSFER_CONFIG` | The first instruction that the next write changes | Frame |
| 0x2CC-0x2D3 | `VSH_CODETRANSFER_DATA` | Instructions | Frame |
| 0x2D5 | `VSH_OPDESCS_CONFIG` | The first operand descriptor that the next write changes | Frame |
| 0x2D6-0x2DD | `VSH_OPDESCS_DATA` | Operand descriptors | Frame |

*Table A.10. The vertex program. Data registers that are adjacent have the same function. The engine writes all values to the first one.*

<!-- navigation -->

---

[← Faults and their causes](36-failures.md) · [Contents](README.md) · [Combiner →](b-combiner.md)
