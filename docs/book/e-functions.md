# Functions

![Four sheets with lines of code. One word on each sheet is red.](img/open-e.svg)

**This appendix gives the functions of the scene renderer. The headers in `include/citrogx` are the source, and their comments give all rules.**

## The loop of a game

All names are in the namespace `citrogx`. The names of `hand.hpp` are in `citrogx::hand`, and the names of `native_format.h` are in `citrogx::native`. Call the functions from one thread. [Figure E.1](img/call-map.svg) shows when a game calls the most important ones.

![A box with the functions of a step between two smaller boxes. A red arrow goes from the last box back to the step.](img/call-map.svg)

*Figure E.1. The most important functions in the loop of a game.*

The next table gives the functions that control the renderer and the step.

| Function | Result |
|---|---|
| `start(report, post)` | Allocates the memory and starts the worker. `report` gets lines of text about errors. `post` reserves the VRAM for the effects of Table E.8. Open GSP before this call. |
| `startDual(report, post)` | Starts both LCDs. Returns false if there is insufficient memory. |
| `selectScreen(screen)` | Selects `Screen::Top` or `Screen::Bottom` within a step. See [Chapter 32](32-interface.md#two-screens). |
| `stop()` | Waits for the last list, stops the worker and releases the memory. |
| `stopped()` | True if the GPU does not reply. Do not record a step after that. |
| `beginStep(pictures)` | Opens a step with 0, 1 or 2 pictures. It waits until the oldest record is free. |
| `endStep()` | Gives the record to the worker. |
| `endOffscreenStep()` | Gives a step with one picture to the worker, but does not change the LCD. If it returns false, the step stays open. |
| `dropStep()` | Closes the open step without a picture. The LCDs keep their pictures. |
| `step()` | The number of the open step. `endStep()` adds 1. |
| `lastUse()` | The number of the open step. After `endStep()`, the number of the last step. Before the first step, the largest unsigned number. |
| `drawn(step)` | True if the GPU completed the lists of this step. |
| `waitDrawn(step)` | Waits until `drawn(step)` is true. False for an open step, or if the GPU stops. |
| `finish()` | Waits for all lists that the game submitted. |
| `refreshes()` | The number of refreshes of the top LCD after `start()`. |
| `waitRefresh(count)` | Waits until `refreshes()` is `count`. It returns immediately if the GPU stopped. |
| `picturesForStep(rate)` | The number of pictures for the next step. A rate of 60 gives 2, and 0 lets the engine decide. See [Chapter 18](18-two-pictures.md). |
| `drawingPair()` | True in a step with two pictures. |
| `blendLevels(on)` | Mixes two texture levels for all images with `minFilter` 4 or 5. See [Chapter 6](06-textures.md). |

*Table E.1. Control of the renderer.*

## Memory

[Chapter 11](11-architecture.md) shows the memory of a step, and [Chapter 19](19-texture-cache.md) shows the cache. This table gives the functions for the two.

| Function | Result |
|---|---|
| `keep<T>(count)` | Memory for one step, with the default values of T. |
| `keepBytes(size)` | The same memory without a type. |
| `keepSurface(surface)` | A copy of a surface. Two equal surfaces in sequence get one copy. |
| `vertices<T>(count)`, `vertexBytes(size)` | Memory for one step that the GPU can read. |
| `keepImage(format, w, h)` | A texture for one step. The sizes are powers of two: w and h go from 3 to 10. |
| `pixelsOf(image)` | The address of its texels. |
| `mark()`, `rewind(mark)` | Removes all entries after the mark, on the two screens, and selects the screen of the mark. Then set the camera, the viewport and the scissor again. `mark()` returns null if the record is full, and `rewind()` ignores null. |
| `fileLoaded(address, size)` | Lets the cache copy this memory to VRAM. |
| `memoryTaken(address, size)` | Deletes these copies. Call it before you change or free the memory. |
| `useVideoMemory(images, meshes)` | Selects the data that the cache copies. |

*Table E.2. Memory. The functions of the first five rows return null if the record is full.*

## The view

The next table gives the functions for the camera and the screen. Positions on the screen start at the top left corner.

| Function | Result |
|---|---|
| `camera(slot, view, projection)` | Sets the camera. The slot connects it with the camera of the last step. |
| `flat(projection)` | Sets a projection without a camera, for the interface. |
| `viewport(x, y, w, h)` | Sets the rectangle of the picture. |
| `scissor(x, y, w, h)` | Sets the rectangle that a draw can change. |
| `clearColor(rgba)` | Sets the first color of this step as 0xRRGGBBAA. Without this call, it is black. |
| `emptyPicture()`, `emptyPicture(rgba)` | Writes one color, the far depth and zero marks in the middle of a step. Then set the camera again. |
| `world()` | A pose for vertices in the world. |
| `origin()` | Subtract this point from the vertices for `world()`. |
| `eye()` | A pose for vertices in front of the camera. |
| `eyePlace()` | The position of the last camera in the world. |
| `eyes()` | A number that changes with the camera, the viewport, the scissor and the target. |

*Table E.3. The view. The slots are `Scene`, `Wind`, `Shadows`, `Fade`, `Particles`, `Preview` and `Extra0` to `Extra5`.*

A renderer that started with `start()` can also draw a simple picture on the lower screen. The next table gives its functions. [Chapter 32](32-interface.md#two-screens) compares this method with `startDual()`.

| Function | Result |
|---|---|
| `lowerScreen(rgba)` | Sends the next draws to the lower screen. False if there is no memory, or after `startDual()`. |
| `upperScreen()` | Sends the next draws to the upper screen again. |
| `keepUpper()` | Ignores the draws to the upper screen in this step. The upper LCD keeps its picture. |
| `lowerPicture()` | The last full picture as 320 columns of 240 RGB565 pixels, or null. |

*Table E.4. The lower screen after `start()`.*

## Draws

Each draw has a surface and a pose. The next table gives the functions.

| Function | Result |
|---|---|
| `mesh(surface, pose, model, shape, vertices)` | Draws one shape of a model. `vertices` replaces its vertices. |
| `copies(surface, pose, model)` | Draws shape 0 one time for each matrix of the pose. |
| `batch(surface, pose, primitive, vertices, count)` | Draws `Triangles`, a `Strip`, a `Fan` or `Quads`. |
| `batch(surface, pose, vertices, indices, count)` | Draws triangles with indices of 16 bits. |
| `quads<V>(surface, pose, count)` | Gives memory for 1 to 128 quads and draws them. |
| `mistQuads(surface, count)` | Gives memory for soft quads. See [Chapter 31](31-mist-and-particles.md). |
| `directMist(on)` | Draws all mist at the full size. |
| `movement(x, y, z)` | Changes a movement after the last step into three 16-bit numbers. |

*Table E.5. Draws. `batch()` and `quads()` also have a form with flags and a stride, for a vertex of your own.*

The type of the vertex sets its contents. This table gives the four types of the engine.

| Type | Bytes | Contents |
|---|---:|---|
| `PlainVertex` | 16 | Position, color |
| `Vertex` | 24 | Position, texture coordinate, color |
| `MovingVertex` | 32 | Position, movement, texture coordinate, color |
| `MovingVertex2` | 40 | Position, movement, two texture coordinates, color |

*Table E.6. The vertices for `batch()` and `quads()`.*

A `Surface` tells how the pixels get their color, and a `Pose` tells where the vertices go. The next table gives their members.

| Member | Contents |
|---|---|
| `Surface::look` | The stages and the coordinates. |
| `Surface::image` | One image for each unit. A null pointer gives white. |
| `Surface::texture` | A matrix for each texture coordinate, or null. |
| `Surface::light` | Two lights, or null. |
| `Surface::colors` | The colors of [Table 14.2](14-materials.md#constants), and the colors of the material and of the ambient light. |
| `Surface::pixel` | The alpha test, the blend, the depth test and the side to reject. |
| `Surface::fogStart`, `fogEnd`, `fogRound` | The distances of the fog. `fogRound` adds fog at the sides of the view. |
| `Surface::channel` | The lights that act on the color and on the alpha. |
| `Surface::worldTextures` | Bit n selects world space for the coordinate of unit n. |
| `Surface::marks`, `mark` | The stencil operation of [Chapter 24](24-marks.md) and its bit. |
| `Pose::now`, `before`, `count` | The matrices of this step and of the last step. |
| `Pose::even` | One byte for each matrix. The value 0 asks for a test of its scale, for the normals. |
| `Pose::eye` | The matrices go to the camera, and not to the world. |
| `Pose::bent` | The texture coordinates come from the vertices after the matrices. |

*Table E.7. The members of `Surface` and `Pose`. All are optional except `look`, `pixel`, `now` and `count`.*

## Effects and copies

The functions of the next table use the picture that is in the target at that time.

| Function | Result |
|---|---|
| `post(settings)` | Adds bloom, corner shade or strong light to the full screen. See [Chapter 26](26-bloom.md) and [Chapter 27](27-occlusion.md). |
| `postReady()` | True if `start()` reserved the memory for them. |
| `zone(zone)` | Puts a mask on the subsequent draws. Null removes it. |
| `zoned()` | True if there is a mask. |
| `zoneTookFog()` | True if the mask used the stage of the fog. Then draw the fog as a separate layer. |
| `copyPicture(copy, x, y, w, h, keep)` | Copies a rectangle of the screen. The copy is `Soft`, `Sharp` or `Depth`. See [Chapter 9](09-copies.md). |
| `silhouette(n)`, `picture()` | Selects and clears one of eight cells for a shadow. `picture()` goes back to the screen. Then set the camera again. |
| `silhouettes()` | The image that holds the cells. |
| `inSilhouette(n, s, t)` | The texture coordinate of a point in cell n. Stay half a texel from the edge. |
| `beginLayer(n)`, `picture()` | Draws into layer 0 or 1, of 128 × 128 pixels. `picture()` goes back to the screen. |
| `layerImage(n)` | The image of this layer. A `Soft` copy replaces the two layers. |
| `planeRows(first, rows)` | Memory for rows of 256 RGBA8 pixels of a plane. The two numbers are multiples of 8. |
| `planeImage()` | The image of the plane, 256 × 512 texels. It uses the memory of the `Sharp` copy. |

*Table E.8. Effects and copies in VRAM.*

The functions of this table send data to the CPU. The data is ready some steps later.

| Function | Result |
|---|---|
| `askDepth(x, y)` | Asks for the depth of one pixel. |
| `depthAnswer(question, depth)` | True if the answer is ready. Here, 0 is near and 0xFFFFFF is far. |
| `readPicture(pixels)` | Copies the selected screen as 400 or 320 columns of 240 RGB565 pixels. |
| `readMarks(pixels, first, columns)` | Copies columns of the depth and the stencil. |
| `markAt(pixels, column, y)` | The stencil value of one pixel in this copy. |
| `keepPicture(pixels)` | Stores the full picture as a texture of 512 KiB for later steps. An image with `picture` = `kOwnPicture` reads it. |
| `capture(pixels)` | Copies the top LCD as 400 × 240 BGR pixels, bottom row first. |
| `captureBottom(pixels)` | Copies the lower LCD as 320 × 240 BGR pixels, bottom row first. Allocate `kBottomCaptureBytes` bytes. |

*Table E.9. Data for the CPU. For `readPicture()`, `readMarks()` and `keepPicture()`, wait until `drawn(step)` is true.*

## Materials

[Table 7.2](07-combiners.md#one-stage) gives the operations of a stage, and [Appendix B](b-combiner.md) gives its sources. The two use the names of `hand.hpp`. This table gives the other functions of the header, and [Chapter 14](14-materials.md) shows how to use them.

| Function | Result |
|---|---|
| `look(stages, start)` | Makes a look with a maximum of six stages. `start` is the first value of the buffer. |
| `addStage(look, stage)` | Adds one stage at the end. |
| `raster(look, low, high)` | The light of the vertex moves the color from `low` to `high`. |
| `from(look, unit, generator, divided)` | Selects the source of a texture coordinate. |
| `keeping(look, n)` | Stores stage n in the buffer. Stage n + 2 can read it. |
| `fogged(look)` | Adds the fog. It uses one unit and one stage. |
| `rejectLook(look, rule)` | Stops the compiler, or makes the draw invalid. |
| `parameters(first)`, `all(p)` | Makes a constant from four parameters, or from one. |
| `colorAlpha(a, b)` | A constant with the color of a and the alpha of b. |
| `pixels(blend, depth, cull, alphaTest)` | Makes a pixel state. A second blend after the first one is for the alpha. |
| `unseen(depth, cull, alphaTest)` | A pixel state that writes only depth. |
| `surface(look, pixel)` | A surface that uses the colors of its vertices. |
| `marked(surface, marks, mark)` | Adds a stencil operation. |

*Table E.10. The functions that make a surface.*

A pixel state has a blend and a depth mode. [Chapter 8](08-tests.md) gives the factors of each blend: `Opaque`, `Over`, `Lighter`, `Added` and `Multiplied`. The depth modes are `NoDepth`, `DepthTested` and `DepthWritten`. For a different test, use `Nearer`, `NearerOrSame`, `Farther` or `FartherOrSame`.

The next table gives the functions of the native format.

| Function | Result |
|---|---|
| `texelIndex(column, row, width)` | The position of a texel in the memory of a texture. |
| `bitsPerPixel(format)` | The bits of one texel. |
| `validLook(look)` | True if all indices of the look are in their limits. |
| `blendWord(…)`, `depthWord(…)`, `alphaWord(…)` | The value of a register for `PixelState`. |
| `parametersOf(look, colors, values)` | Calculates the 76 parameters of a surface. |
| `clampByte(value)` | Limits a number to 0 and 255. |

*Table E.11. The functions of `native_format.h` and `parameters.hpp`.*

## Measurements and tests

This table gives the functions that find a fault or a slow draw.

| Function | Result |
|---|---|
| `numbers(reset)` | The times and the counters of [Table 17.3](17-device.md#the-time-of-a-picture), and the use of the cache. |
| `costs(line, pictures)` | Measures the time of each draw in the next pictures. |
| `keepLists(sink, pictures)` | Gives the command lists of the next pictures to the function `sink`. If the GPU stops, `sink` also gets that list. |
| `auditLists()` | Keeps a copy of each list. If the GPU stops, the report shows the list that the CPU wrote. |
| `cadence()` | The sums of the times and of the pictures after `start()`. |
| `projectionCheck(reset)` | The largest difference between the scales of x and y in a scene camera. |
| `awaitLatest()` | Waits up to seven refreshes for the last picture. |
| `captureBetween(pixels)` | Copies the first picture of a pair, in the format of `capture()`. |

*Table E.12. Measurements.*

On a computer, `host/picture.hpp` gives the software PICA200 of [Chapter 20](20-software-pica.md). Its names are in `citrogx::host`, as in this table.

| Function | Result |
|---|---|
| `setScale(n)` | Uses n × n samples for each pixel. Call it before `start()`. |
| `draw(scene, pictures)` | Records one step with the function `scene` and returns the last picture. |
| `lcd()` | The picture on the LCD. |
| `buffer(address, w, h, format, rowWidth)` | The picture in a color buffer. |
| `compare(a, b, limit)` | The largest and the mean difference, and the share of pixels above the limit. |
| `writePng(path, picture)` | Writes a PNG file. |
| `gpu()`, `memory()` | The model of the GPU, with its functions `onDraw`, `onTriangle` and `onFragment`, and its memory. |

*Table E.13. Functions for a computer.*

## Constants

[Table 11.4](11-architecture.md#limits) gives the limits of the engine. This table gives the names of the constants.

| Name | Value | Use |
|---|---:|---|
| `kMostQuads`, `kMostStride` | 128, 40 | Quads and bytes of a vertex in one call of `quads()` |
| `kMostCopies`, `kMostDepths` | 24, 64 | Copies and depth questions in one step |
| `kSilhouettes`, `kSilhouetteSize` | 8, 128 | Shadow cells, and their width |
| `kPictureBytes`, `kCaptureBytes` | 524,288, 288,000 | Memory for `keepPicture()` and `capture()` |
| `kBottomCaptureBytes` | 230,400 | Memory for `captureBottom()` |
| `kMarksColumn` | 256 | Words in one column of `readMarks()` |
| `kMostMovement` | 1,000 | `movement()` gives 0 from this distance |
| `kZoneMark` | 7 | The stencil bit of a mask |
| `kGpuAlign` | 128 | The alignment of textures and of model data |
| `kGroupMatrices`, `kClusterTriangles` | 20, 96 | Matrices in one draw, triangles in one cluster |
| `kNormalOne`, `kMovementOne` | 16,384, 32 | The number that is 1.0 in a normal and in a movement |
| `kWriteColor`, `kWriteAlpha`, `kWriteDepth` | 0x700, 0x800, 0x1000 | The parts of a pixel that a draw writes, for `depthWord()` |
| `kNoBlend`, `kCover` | — | Blend words for an opaque draw. `kCover` writes an alpha of 0 |

*Table E.14. Constants. The rows from `kGpuAlign` are in `native_format.h`.*

<!-- navigation -->

---

[← From GX to PICA200](d-gx-to-pica.md) · [Contents](README.md) · [Verification →](f-verification.md)
