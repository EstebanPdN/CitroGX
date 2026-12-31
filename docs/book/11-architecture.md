# The parts of the engine

![Four planes: the game, CitroGX, libctru and the PICA200](img/open-11.svg)

**The engine has two threads. One thread records what the game draws. The other one changes the record into commands for the GPU. This chapter shows the parts, their memory and their limits.**

## From the game to the screen

The game calls functions such as `mesh()` and `batch()`. These functions do not draw. Each one writes a short entry into a **record** and returns. At the end of the step, the game gives the record to the worker thread and starts the next step.

The **worker** reads the record from the first entry to the last. It removes the parts that the camera does not see, and it writes commands for the other parts. The result is a **list**. A queue gives the lists to the GPU, one after the other. When a picture is complete, the copy unit moves it to a buffer of the LCD. [Figure 11.1](img/engine-map.svg) shows this path.

![Four units in one row: game thread, worker, GPU and LCD. Between them: three records, four lists and three LCD buffers](img/engine-map.svg)

*Figure 11.1. The units and the memory between them. Each unit writes one buffer while the next unit reads a different one.*

Three records are necessary. The game writes step N. The worker reads step N − 1. The matrices of step N − 2 must stay in memory, because the worker uses them to find the middle of a movement.

On a New Nintendo 3DS the worker has a processor core of its own. On an Old Nintendo 3DS it uses the core of the game.

## The loop of a game

This is the loop of the cube example. It makes one step in the time of two pictures.

```cpp examples/cube/main.cpp
while (aptMainLoop() && !gx::stopped()) {
    ...
    const auto next = gx::refreshes() + pictures;
    gx::beginStep(pictures);
    if (gx::stopped()) {
        break;
    }
    ...
    const auto now = rotateY(angle);
    ok = draw(before, now, hidKeysHeld() & KEY_B);
    gx::endStep();
    ...
    before = now;
    gx::waitRefresh(next);
}
gx::stop();
```

1. `refreshes()` gives the number of pictures that the LCD showed since the start. The step ends two pictures later.
2. `beginStep(2)` asks for two pictures. It waits until the oldest record is free.
3. `stopped()` is true if the GPU does not reply. Do not record a step after that.
4. `draw()` records the scene. All calls between `beginStep()` and `endStep()` must come from one thread.
5. `endStep()` gives the record to the worker and returns immediately.
6. `waitRefresh()` waits for the time of the next step.
7. `stop()` waits for the last picture and releases the memory.

## The memory of a step

A record has 1,536 KiB of linear memory. It fills from its two ends, as [Figure 11.2](img/step-memory.svg) shows. Entries, matrices and surfaces come from the low end. Vertices and small textures come from the high end.

![One long bar. A narrow part at the left holds entries. A part at the right holds vertices. The middle is free](img/step-memory.svg)

*Figure 11.2. The record of the island scene of Chapter 26, at the correct scale. The scene has 37 draws and 38,546 triangles.*

The game can use this memory for its own data. The next table gives the functions. They return a null pointer if the two ends meet.

| Function | End | Address | Use it for |
|---|---|---|---|
| `keep<T>(count)` | Low | Multiple of 8 | Matrices, poses, surfaces, lights |
| `keepSurface(surface)` | Low | Multiple of 8 | A surface that changes in each step |
| `vertices<T>(count)` | High | Multiple of 32 | Vertices and indices |
| `keepImage(format, w, h)` | High | Multiple of 128 | A texture that the processor writes |

*Table 11.1. Four functions give memory for one step. The engine uses the same memory again three steps later.*

The worker writes the vertices back from the processor cache before it submits a list. Thus a flush of the data from `vertices()` is not necessary.

## The entries of a record

An entry has a type, the address of the next entry, and its own data. The largest entry has 48 bytes. An entry for a mesh does not hold the mesh. It holds the addresses of the surface, the pose and the model. This table gives all types.

| Entry | Function | Bytes | What the worker does |
|---|---|---:|---|
| Camera | `camera()`, `flat()` | 16 | Sends the projection and starts a new set of matrices. |
| Viewport | `viewport()` | 24 | Sets the rectangle of the draw. |
| Scissor | `scissor()` | 16 | Sets the rectangle that can change. |
| Clear | `emptyPicture()` | 16 | Writes one color, the far depth and zero marks to the screen. |
| Mesh | `mesh()` | 32 | Draws the parts of one shape that the camera sees. |
| Copies | `copies()` | 32 | Draws one shape for each matrix of a pose. |
| Batch | `batch()`, `quads()` | 32 | Draws vertices from the game. |
| Mist | `mistQuads()` | 32 | Draws soft quads into a small target, then over the picture. |
| Silhouette | `silhouette()`, `picture()` | 16 | Goes to a cell of the shadow target, or back to the screen. |
| Copy | `copyPicture()` | 32 | Copies the color or the depth into a texture. |
| Read | `readPicture()`, `readMarks()`, `keepPicture()` | 16 | Ends the list and adds a copy to main memory. |
| Post | `post()` | 40 | Adds bloom and corner shade. |
| Top, bottom | `selectScreen()` | 8 | Changes the target to one of the two screens of `startDual()`. |
| N64 | `n64::draw()` | 48 | Draws a converted list of a Nintendo 64 game, or vertices of the game. |

*Table 11.2. The fifteen types of entry, with their size on the console. The function `lowerScreen()` starts a second row of entries in the same record.*

The order of the entries is the order of the draws. The engine does not sort them. The game must draw far transparent surfaces before near ones, as it did on its first console.

## Data that the record borrows

An entry points to data of the game. If the game changes this data too early, the picture shows the change. It can also show part of the change. Use one of these three methods:

- **Fixed data.** Models, looks and textures that never change. Keep them until `stop()` returns.
- **Data of one step.** Use the functions of Table 11.1. The engine keeps this data as long as necessary.
- **Data of your own.** Do not change it until `drawn(step)` is true for the last step that uses it.

> [!CAUTION]
> Before you release a buffer, call `waitDrawn(step)` and make sure that it returns true. A GPU that does not reply can continue to read the buffer. In that condition, do not release it.

The GPU reads vertices, indices and textures from linear memory only. The engine ignores a draw if its vertices are in a different memory. It uses a white texture if the address of a texture is not a multiple of 128 bytes, and `numbers().crooked` counts these textures.

## The source files

The engine has one folder for its public files and one for its own files. The next table gives the work of each file.

| File | Its work |
|---|---|
| `include/citrogx/render.hpp` | All functions that a game calls. |
| `include/citrogx/hand.hpp` | Materials that you write by hand. See Chapter 14. |
| `include/citrogx/native_format.h` | The format of models and textures. See Chapter 15. |
| `include/citrogx/post.hpp`, `mist.hpp`, `zone.hpp` | Effects: bloom, corner shade, mist and masks. |
| `include/citrogx/cadence.hpp`, `audit.hpp` | One or two pictures for each step, and tests of the lists. |
| `src/render.cpp`, `src/record.hpp` | The public functions, the record and the loop of the worker. |
| `src/painter.cpp` | Goes through the record. Targets, copies and the camera. See Chapter 16. |
| `src/material.cpp` | Changes a surface into registers. |
| `src/geometry.cpp`, `src/bounds.cpp` | Matrices, vertices, draws, and the tests against the view. |
| `src/post.cpp` | The passes of the effects. |
| `src/device.cpp` | The queue, the interrupts and the LCD. See Chapter 17. |
| `src/video.cpp` | The texture cache in VRAM. See Chapter 19. |
| `src/shaders/` | The vertex programs. |
| `host/` | The software PICA200 for tests on a computer. See Chapter 20. |
| `include/citrogx/commands.hpp`, `packets.hpp`, `draw.hpp`, `quads.hpp` | Command lists for a game with its own queue. See Chapter 3. |
| `include/citrogx/canvas.h`, `raster.h` | Two different frame loops for games with tiles and sprites. See Chapter 3. |
| `include/citrogx/n64.hpp`, `src/n64.cpp` | Draws of converted Nintendo 64 models. See Chapter 15. |
| `include/citrogx/normals.hpp`, `shadow_cascade.hpp`, `seams.hpp`, `thin_band.hpp` | Calculations on the processor for light, shadows and thin shapes. |
| `include/citrogx/gba/`, `ds/`, `snes/`, `gx/`, `doom/` | Parts for ports from other consoles. A game that does not use them does not link them. |
| `hd/` | A second renderer with maps of the sun, `CitroGX::HD`. See Chapter 35. |
| `tools/` | Converters that run only on a computer. |

*Table 11.3. The files of the engine. The files in `src` and `include/citrogx`, without the folders for other consoles, have approximately 12,000 lines.*

## Limits

This table gives the limits of the engine and what occurs past each one.

| Limit | Value | Past the limit |
|---|---|---|
| Memory of one step | 1,536 KiB | The function returns null, or the engine ignores the draw. `lost` increases. |
| Commands of one picture | 640 KiB | The engine ignores the remaining draws. `lost` increases. |
| Matrices in one draw | 20 | The converter must divide the shape into groups. |
| Images and stages in one look | 3 and 6 | The compiler rejects the look. |
| Lights on one surface | 2 | The surface has no more positions for lights. |
| Copies of the picture in one step | 24 | The engine ignores the request. |
| Depth questions in one step | 64 | `askDepth()` returns `~0u`. |
| Silhouettes in one step | 8 | The engine ignores the request. |
| Width and height of a texture | 8 to 1,024 | `keepImage()` returns null. |

*Table 11.4. The limits. The function `numbers()` gives the value of `lost`.*

The records and the lists use 7,221 KiB of linear memory, or 5,941 KiB with the short queue of [Chapter 2](02-memory.md#short-command-queue). The targets and the texture cache use all the VRAM, as [Chapter 2](02-memory.md) shows. Thus a game must not allocate VRAM after `start()`.

<!-- navigation -->

---

[← The cost of a picture](10-cost.md) · [Contents](README.md) · [The first triangle →](12-first-triangle.md)
