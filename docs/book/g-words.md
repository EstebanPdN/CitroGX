# Words

![Four tiles with the letters W, O, R and D](img/open-g.svg)

**One word has one meaning in this book. The last column gives the chapter that shows it.**

The next four tables give the words in alphabetical order. The words of [Table 0.2](00-about.md), for example *picture*, *step* and *target*, are not in these tables.

## A to C

| Word | Meaning | Chapter |
|---|---|---:|
| Alpha | The fourth value of a color. It is the opacity, or a number for an effect. | [8](08-tests.md) |
| Alpha test | A comparison that removes a pixel because of its alpha. | [8](08-tests.md) |
| Ambient light | Light that has no direction. A surface in the shade gets only this light. | [23](23-vertex-light.md) |
| Attribute | One value of a vertex: its position, its normal, its color or a texture coordinate. | [4](04-vertices.md) |
| Batch | A draw whose vertices the program writes again in each step. | [12](12-first-triangle.md) |
| Bias | A number that moves a selection. A bias of −1 selects a larger texture level. | [6](06-textures.md) |
| Blend | The operation that mixes a new pixel with the pixel in the target. | [8](08-tests.md) |
| Bloom | Light that goes from a bright area to the pixels around it. | [26](26-bloom.md) |
| Buffer | In the combiner: a color that a later stage can read. | [7](07-combiners.md) |
| Cluster | A group of 96 triangles or less, with one box around it. | [16](16-painter.md) |
| Combiner | The unit that calculates the color of a pixel in six stages. | [7](07-combiners.md) |
| Constant | A color that a draw gives to one stage. It is the same for all pixels. | [7](07-combiners.md) |
| Copy | The picture or its depth, stored as a texture for a later draw. | [9](09-copies.md) |
| Corner shade | The function of the engine that makes corners darker. It is a type of occlusion. | [27](27-occlusion.md) |
| Culling | The test that removes the front or the back of all triangles. | [5](05-triangles.md) |

*Table G.1. The words from A to C.*

## D to L

| Word | Meaning | Chapter |
|---|---|---:|
| Depth | The distance from the camera, from 1 (near) to 0 (far). | [5](05-triangles.md) |
| Depth of field | The effect that makes far or near objects soft. | [28](28-depth-of-field.md) |
| Device | The part of the engine that speaks to the console. | [17](17-device.md) |
| ETC1 | A texture format with 4 bits for each texel. | [6](06-textures.md) |
| Fill | A job that writes one value into a part of the memory. | [9](09-copies.md) |
| Flush | The operation that writes the data of a cache to the memory. | [2](02-memory.md) |
| Fog | The color of the air. It covers an object as the distance grows. | [21](21-fog.md) |
| GX | The graphics library of the GameCube. | [D](d-gx-to-pica.md) |
| Index | A number that selects a vertex. | [4](04-vertices.md) |
| Job | One entry in the queue of the GPU: a list, a fill, a copy or a transfer. | [9](09-copies.md) |
| Level | One size of a texture. Level 0 is the largest. | [6](06-textures.md) |
| Light map | A texture that contains the light of a surface. | [33](33-woods.md) |
| Linear memory | The part of the main memory that the GPU can read. | [2](02-memory.md) |
| Look | The stages, the textures and the constants of a material. | [14](14-materials.md) |

*Table G.2. The words from D to L.*

## M to R

| Word | Meaning | Chapter |
|---|---|---:|
| Marks | The name of the engine for the stencil: 8 bits for each pixel. | [24](24-marks.md) |
| Middle picture | A picture between two steps. The engine calculates it. | [18](18-two-pictures.md) |
| Mipmaps | The smaller levels of a texture. | [6](06-textures.md) |
| Normal | A vector that points away from the surface. | [4](04-vertices.md) |
| Occlusion | The loss of ambient light where a different object is near. | [27](27-occlusion.md) |
| Overdraw | The number of fragments on one pixel. | [8](08-tests.md) |
| Painter | The part of the engine that makes a command list from a record. | [16](16-painter.md) |
| Pixel state | The blend, the depth test, the alpha test and the culling of a draw. | [14](14-materials.md) |
| Pose | The matrices of a mesh in this step and in the step before it. | [13](13-cube.md) |
| Projection | The matrix that puts a point on the screen. | [13](13-cube.md) |
| Projective texture | A texture that lies on a surface as the picture of a projector. | [25](25-shadows.md) |
| Quad | A shape with four corners. The GPU draws it as two triangles. | [13](13-cube.md) |
| Ramp | A texture that changes one number into a color. | [22](22-toon-light.md) |
| Raster | In a material: the color that comes from the vertices. | [7](07-combiners.md) |
| Refraction | The change of direction of the light in water, in glass or in hot air. | [30](30-refraction.md) |
| Register | A number in the chip that selects how a unit operates. | [3](03-command-lists.md) |

*Table G.3. The words from M to R.*

## S to W

| Word | Meaning | Chapter |
|---|---|---:|
| Scissor | A rectangle that limits the pixels of a draw. | [12](12-first-triangle.md) |
| Silhouette | The form of an object in one color, from the position of the light. | [25](25-shadows.md) |
| Stencil | A number of 8 bits for each pixel. A draw can compare it and change it. | [24](24-marks.md) |
| Surface | The material of a draw, with its images, its light and its pixel state. | [14](14-materials.md) |
| Texture coordinate | Two numbers, `s` and `t`, that give a position on a texture. | [4](04-vertices.md) |
| Texture copy | A job that copies parts of a picture without the draw units. | [9](09-copies.md) |
| Tile | A block of 8 × 8 pixels or texels. | [5](05-triangles.md) |
| Toon light | Light with a hard border between a bright color and a dark color. | [22](22-toon-light.md) |
| Transfer | The job that copies a target to the memory of the LCD. | [9](09-copies.md) |
| Unit | A part of the chip with one function. | [1](01-one-picture.md) |
| Vertex program | The program that the GPU runs for each vertex. | [4](04-vertices.md) |
| VRAM | The 6 MB of memory in the GPU. | [2](02-memory.md) |
| Worker | The thread that makes the command lists and sends them. | [11](11-architecture.md) |

*Table G.4. The words from S to W.*

<!-- navigation -->

---

[← Verification](f-verification.md) · [Contents](README.md) · [Sources →](h-sources.md)
