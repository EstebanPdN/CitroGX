<p align="center">
  <img src="docs/brand/header.svg" width="100%" alt="CitroGX Engine 1.1 for Nintendo 3DS">
</p>

<p align="center">
  <strong>A C++20 renderer that writes native PICA200 command lists for Nintendo 3DS.</strong>
</p>

<p align="center">
  <a href="https://github.com/EstebanPdN/CitroGX/releases/download/v1.0/CitroGX-Engine-1.0.pdf">Book 1.0 (PDF)</a> ·
  <a href="docs/book/README.md">Read online</a> ·
  <a href="#examples">Examples</a> ·
  <a href="#build">Build</a> ·
  <a href="https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0">Download 1.0</a> ·
  <a href="CHANGELOG.md">Changes</a>
</p>

<p align="center">
  <a href="https://estebanpdn.github.io/"><img src="docs/images/website.svg" width="142" height="46" alt="Esteban’s Forge"></a>
  <a href="https://discord.com/servers/esteban-s-forge-1533248895663210506"><img src="docs/images/discord-official.svg" width="166" height="46" alt="Join the Discord community"></a>
  <a href="https://www.patreon.com/c/EstebanPdN"><img src="docs/images/patreon.svg" width="216" height="46" alt="Support EstebanPdN on Patreon"></a>
</p>

CitroGX records draw calls for each game step. A second thread builds the command lists. Use it for a source port of a GameCube or Wii game, or for a new 3DS program.

**Version 1.1 is in review.** Build this revision for the new renderers and port tools.
The published packages and PDF above are for 1.0.

[Choose a renderer](docs/techniques.md) · [Build all 21 programs](docs/validation.md) · [Roadmap](ROADMAP.md)

| Port workload | Entry point |
|---|---|
| Standard scenes and paired LCDs | [Scene API](include/citrogx/render.hpp) and [dual-screen example](examples/dual_screen/main.cpp) |
| Silhouettes, sunlight, lamps and visibility | [HD profiles](hd/include/citrogx/hd.hpp), [Nightfall](examples/lighting/main.cpp) and [cascade helpers](docs/shadows.md) |
| Indexed sprites, GBA and SNES | [Canvas](include/citrogx/canvas.h), [GBA](docs/gba.md), [Raster](docs/snes.md) and [ordered lists](docs/book/quads.md) |
| DS and N64 | [DS port modules](docs/ds.md) and [Fast3D](tools/n64/README.md) |
| GX, Lua and Doom | [GX migration](docs/gx.md), [Lua 5.0](docs/lua50-aot.md) and [GZDoom](docs/doom/README.md) |

### GX and script integration

Source ports can opt into each of these features separately.

- [Migrate 85 GX entry points](docs/gx.md) using typed state, [geometry blocks](docs/gx-geometry.md), [material and raster banks](docs/gx-state.md) and a renderer supplied by the port. The inventory lists the backend requirements and limits for each call.
- [Compile Lua 5.0 control flow to C++](docs/lua50-aot.md) at build time. The generator covers all 35 instructions. The application supplies the value semantics and can use [native event callbacks](docs/lua50-host.md) for fixed bindings.
- [Share a quad index table](docs/book/03-command-lists.md#resident-draws-and-indexed-quads) across glyphs and sprites.

<p>
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/frame-still.webp">
    <img src="docs/images/frame.webp" width="100%" alt="One frame of Twilight Princess as six sheets of glass: sky, ground, trees, people, shadows and interface. The screen at the top right fills when a sheet comes in">
  </picture>
</p>

This is one frame of *Twilight Princess* in its 3DS port, where the renderer started. Each sheet holds the draws of one group. The screen shows the picture after each group.

Ports that already batch 2D tiles and sprites can use the [Canvas C API](include/citrogx/canvas.h). Read [how to record a frame](docs/book/03-command-lists.md#a-canvas-for-indexed-2d-draws) or run the [pixel checks](examples/canvas/main.cpp) in `canvas.3dsx`.

### Porting from Game Boy Advance

The [GBA equivalence guide](docs/gba.md) maps each operation to a build tool, an ARM11 helper or a PICA200 pass. Use [`<citrogx/gba.h>`](include/citrogx/gba.h) from C11 or C++20. Compile branches and callbacks [ahead of time](docs/gba-flow.md). The [GBA example](examples/gba/main.cpp) builds its own tiles and checks 16,384 pixels on the 3DS.

## What it does

<table>
  <tr>
    <td width="50%" valign="top"><strong>Native command lists</strong><br>The engine writes the registers of the GPU. It does not translate GX commands while the game runs.</td>
    <td width="50%" valign="top"><strong>Two threads</strong><br>The game records a step while a worker builds the lists of the step before it.</td>
  </tr>
  <tr>
    <td valign="top"><strong>60 pictures from 30 steps</strong><br>A draw has the pose of two steps. The engine draws the picture between them.</td>
    <td valign="top"><strong>Materials in C++</strong><br>Constant expressions set the six combiner stages, the tests and the blend.</td>
  </tr>
  <tr>
    <td valign="top"><strong>Textures and meshes in VRAM</strong><br>The engine copies the data in use to VRAM, where the GPU reads it faster.</td>
    <td valign="top"><strong>Bloom and ambient occlusion</strong><br>One call adds the two effects to the finished scene.</td>
  </tr>
  <tr>
    <td valign="top"><strong>Shadows and marks</strong><br>The GPU draws the outlines of eight bodies in each step. Eight stencil bits select pixels.</td>
    <td valign="top"><strong>A PICA200 for your computer</strong><br>A software model of the GPU draws the examples and tests each change without a console.</td>
  </tr>
</table>

## Nintendo DS source ports

The [Nintendo DS guide](docs/ds.md) maps model commands, textures, layers, lighting, arithmetic, sound and control flow to build tools, ARM11 routines and PICA200 packets. Link `CitroGX::DS` for direct access to the two screens and the libctru queue. Each mapping links to its tests and explains its limits.

## Effects

<p>
  <picture>
    <source media="(prefers-reduced-motion: reduce)" srcset="docs/images/effects-still.webp">
    <img src="docs/images/effects.webp" width="100%" alt="Five effects, one after the other: shadows, water, depth of field, bloom and ambient occlusion. A line goes across each picture and turns the effect on">
  </picture>
</p>

The PICA200 has no programmable pixel shaders. The book shows how to make each effect with a series of draws.

| Effect | How it operates | Chapter |
| :--- | :--- | :--- |
| **Shadows** | The GPU draws the outline of a body from the direction of the light. It lays this picture on the ground. | [25](docs/book/25-shadows.md) |
| **Water** | Two images move across each other and make lines of light. A copy of the screen shows the bed. | [29](docs/book/29-water.md) |
| **Depth of field** | A small soft copy covers the pixels that are far away. The depth buffer selects them. | [28](docs/book/28-depth-of-field.md) |
| **Bloom** | The bright pixels go to a small target. Draws with an offset make them wide, and a last draw adds them. | [26](docs/book/26-bloom.md) |
| **Ambient occlusion** | The depth buffer shows where the corners are. Seven small draws make them darker. | [27](docs/book/27-occlusion.md) |

### Ordered 2D drawing

[QuadList](docs/book/quads.md) writes PICA200 lists for games that supply their own draw order and GX queue. Build [quads](examples/quads/main.cpp) from source to check both views of a postcard in Azahar. The lower screen reports the pixel comparisons.

### Native operations for SNES ports

[Start with the integration guide](docs/book/snes.md) or [look up a source operation](docs/book/snes-equivalents.md). The optional C++20 headers cover video memory, planar tiles, OBJ data, scanline effects, fixed-point projection and ordered spans. Native entry points, timing and audio port helpers connect them to a translated game.

Build [Night train](examples/snes/main.cpp) from source. It generates the scene locally and compares **96,000 LCD pixels per eye** with an integer reference in Azahar. It needs no cartridge or external artwork.

## Native Nintendo 64 meshes

The optional [Fast3D converter and example](tools/n64/README.md) prepare indexed meshes and materials on a computer. The 3DS draws the result with a dedicated PICA200 vertex program. Ports can also submit dynamic vertices and update the lower LCD. See the [Fast3D equivalence table](tools/n64/EQUIVALENCES.md) and [n64.hpp](include/citrogx/n64.hpp) for the native API.

## Examples

Start with [Nightfall](examples/lighting/main.cpp) to compare shadows and glow on the same
geometry. It starts the compact painter, checks its pixels, then restarts with automatic
selection. Press A for the silhouette atlas and B for glow. The [sunlight check](tests/hd_device.cpp)
covers map updates, a local lamp and memory after restart.

The examples generate all shapes and textures. You need no game files.

| 3DS pixel checks | What to look for |
| --- | --- |
| [Canvas](examples/canvas/main.cpp) | UVs, clip edges, depth, stencil, channel conversion, blending and uploads below 64 × 64 pixels |
| [GBA native](examples/gba/main.cpp) | Reversed tiles, a transparent window mask, sprite overlap and alternating blend targets |

<table>
  <tr>
    <td width="50%" valign="top"><p><a href="examples/triangle/main.cpp"><img src="docs/images/triangle.webp" width="100%" alt="A triangle with a red, a green and a blue corner"></a></p><p><strong><a href="examples/triangle/main.cpp">Triangle</a></strong><br>One draw with vertex colors. <a href="docs/book/12-first-triangle.md">Chapter 12</a></p></td>
    <td width="50%" valign="top"><p><a href="examples/cube/main.cpp"><img src="docs/images/cube.webp" width="100%" alt="A cube with a pattern of squares"></a></p><p><strong><a href="examples/cube/main.cpp">Cube</a></strong><br>Perspective, depth, one texture and 60 pictures from 30 steps. <a href="docs/book/13-cube.md">Chapter 13</a></p></td>
  </tr>
  <tr>
    <td valign="top"><p><a href="examples/materials/main.cpp"><img src="docs/images/materials.webp" width="100%" alt="One robot with six materials: image, light, image and light, steps, metal and ghost"></a></p><p><strong><a href="examples/materials/main.cpp">Materials</a></strong><br>Six materials on one model. <a href="docs/book/14-materials.md">Chapter 14</a></p></td>
    <td valign="top"><p><a href="examples/scenes/island.cpp"><picture><source media="(prefers-reduced-motion: reduce)" srcset="docs/images/island-still.webp"><img src="docs/images/island.webp" width="100%" alt="An island with a lighthouse by day, at dusk and at night. The sea moves"></picture></a></p><p><strong><a href="examples/scenes/island.cpp">Effects: Violet Cay</a></strong><br>Toon light, a sea that moves, stencil shadows and beams of light. <a href="docs/book/29-water.md">Chapter 29</a></p></td>
  </tr>
  <tr>
    <td valign="top"><p><a href="examples/scenes/room.cpp"><img src="docs/images/room.webp" width="100%" alt="A room at night with a lamp, a stove, a keeper and a robot"></a></p><p><strong><a href="examples/scenes/room.cpp">Effects: Keeper’s room</a></strong><br>Two lamps, bloom and dark corners. <a href="docs/book/27-occlusion.md">Chapter 27</a></p></td>
    <td valign="top"><p><a href="examples/scenes/cave.cpp"><img src="docs/images/cave.webp" width="100%" alt="A fire in a cave by the sea, with mist on the ground"></a></p><p><strong><a href="examples/scenes/cave.cpp">Effects: Sea cave</a></strong><br>Mist, and hot air above a fire. <a href="docs/book/30-refraction.md">Chapter 30</a></p></td>
  </tr>
</table>

Get the four `.3dsx` files from the [release](https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0) and open them in Azahar. Press **START** to exit. In Triangle, Cube and Materials, press **A** to pause or resume.

The last three scenes are part of [Effects](examples/effects/main.cpp). Try the same scene with and without each effect.

| Control | Action in Effects |
| :--- | :--- |
| **L** or **R** | Select the previous or next scene. |
| **X** | Change the time of day on Violet Cay. |
| **A**, **B**, **Y** | Switch bloom, ambient occlusion or light above white on or off. |
| **D-Pad Up** or **Down** | Add or remove one layer. |
| **Circle Pad** | Move the camera around the scene. |

## Use both screens

<p align="center">
  <img src="docs/images/dual-screen.png" width="400" alt="Azahar shows the moon above the planet on the right and its matching position on the touch radar">
</p>

The [dual screen example](examples/dual_screen/main.cpp) shows the same moon from two angles. Tap the radar to place the moon and pause. Press **A** to resume. Press **START** to exit. Build this example from the source on this branch. The v1.0 release has the first four examples.

Call `gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, false)`, then `gx::startDual()`. Check the result before entering the loop. Leave both LCDs to the engine. For a text console on the bottom LCD, keep using `gx::start()`.

```cpp
gx::beginStep(1);
gx::clearColor(0x0C102AFF);
// Draw the 400 × 240 scene here.
if (gx::selectScreen(gx::Screen::Bottom)) {
    gx::clearColor(0x071C2CFF);
    // Draw the 320 × 240 interface here.
}
gx::endStep();
```

Each step starts on the top LCD. Select `Screen::Top` to return to it in the same step. Selection resets the camera, viewport and scissor. It keeps the pixels and depth of each screen. The two LCDs share one presentation counter. See [chapter 32](docs/book/32-interface.md#two-screens) for coordinates and readback.

## One draw

```cpp
#include <citrogx/hand.hpp>

namespace gx = citrogx;
using namespace gx::hand;

// The color of the vertices. No image, no light and no depth test.
constexpr auto color = look({{keep(Raster), keep(Raster)}});
constexpr auto material = surface(color, pixels(Opaque, NoDepth));
constexpr float screen[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};

void triangle() {
    gx::beginStep(1);
    gx::viewport(0, 0, 400, 240);
    gx::scissor(0, 0, 400, 240);
    gx::flat(screen);
    gx::clearColor(0x101526FF);
    if (auto* v = gx::vertices<gx::PlainVertex>(3)) {
        v[0] = {0.00f, 0.80f, -0.5f, {255, 32, 32, 255}};
        v[1] = {0.42f, -0.40f, -0.5f, {32, 255, 32, 255}};
        v[2] = {-0.42f, -0.40f, -0.5f, {32, 32, 255, 255}};
        gx::batch(&material, gx::eye(), gx::Primitive::Triangles, v, 3);
    }
    gx::endStep();
}
```

Call `gx::start()` once. If it returns `true`, call `triangle()` in the main loop. Call `gx::stop()` before you exit. [Chapter 12](docs/book/12-first-triangle.md) gives the purpose of each line.

## Dual-screen raster API

For a 2D port with its own frame loop, [raster.h](include/citrogx/raster.h) accepts packed triangle lists and batches adjacent rectangles. It uses the CitroGX register writer. The application owns the logic, image data and draw order. Initialize gfx with two double-buffered RGB565 displays. Give the raster API exclusive use of GX until shutdown.

[Chapter 3](docs/book/03-command-lists.md) explains how to draw two color planes, apply [RGB5 arithmetic](include/citrogx/rgb5.h) and present the result. The [on-device test](tests/raster.c) builds as `raster.3dsx` in the default 3DS build. Press START to exit.

## SNES source ports

[Native equivalents and integration guide](docs/snes.md) · [Public C and C++ interface](include/citrogx/snes.h) · [Device checks](tests/snes.c)

Use the ARM11 helpers for tile maps, object selection, scanline effects, Mode 7 and eight-voice audio. Use the PICA200 for priority tests, layer composition, RGB5 arithmetic and presentation. The optional build tool converts fixed tile writes to data before packaging. The source port supplies its game logic and local assets.

The default 3DS build produces `snes.3dsx`. It checks nine groups of operations with generated data and needs no game files.

## Build

1. Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the 3DS tools. Make sure that `DEVKITPRO` gives its folder.
2. Install CMake 3.21, Ninja and Python 3.9, or later versions.
3. From the root of this checkout, build the library and examples. The Canvas and GBA examples require this source revision. The original v1.0 archive predates both.

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake"
cmake --build build
```

The default top-level build writes `build/libcitrogx.a`, the DS and HD libraries, and the
examples that do not need a separate input. For the generated Fast3D pack, ARM contracts
and device tests, follow [the full build](docs/validation.md#build-from-a-clean-checkout).

### Draw on a computer

The software PICA200 reads the same command lists as the console. It uses `picasso` from devkitPro.

```sh
cmake -S host -B build/host -G Ninja
cmake --build build/host
build/host/effects 6 room.png 2 R
```

The last command runs six steps. It simulates **R** on the first step and saves an 800 × 480 picture. Use a positive step count and a scale from 1 to 64. Memory use increases with the square of the scale. [Chapter 20](docs/book/20-software-pica.md) shows how to see one draw or one buffer.

### Add the engine to a port

Put the source in `external/CitroGX`. Replace `port` with the name of your target.

```cmake
add_subdirectory(external/CitroGX)
target_link_libraries(port PRIVATE CitroGX::CitroGX)
```

| Header | Use |
| :--- | :--- |
| [gba.h](include/citrogx/gba.h) | Use the optional [GBA helpers](docs/gba.md) |
| [canvas.h](include/citrogx/canvas.h) | Submit native 2D meshes and transfer either LCD |
| [snes.hpp](include/citrogx/snes.hpp) | Use the optional operations for translated SNES ports |
| [quads.hpp](include/citrogx/quads.hpp) | Draw ordered 2D layers with a caller-owned GX queue |
| [render.hpp](include/citrogx/render.hpp) | Record steps, cameras, meshes, batches and copies of the screen |
| [hand.hpp](include/citrogx/hand.hpp) | Write a material in C++ |
| [post.hpp](include/citrogx/post.hpp) | Add bloom, ambient occlusion and light above white |
| [native_format.h](include/citrogx/native_format.h) | Write a converter for models and images |
| [parameters.hpp](include/citrogx/parameters.hpp) | Set the colors of a material |
| [cadence.hpp](include/citrogx/cadence.hpp) | Measure the pictures on the LCD and select a rate |
| [zone.hpp](include/citrogx/zone.hpp), [mist.hpp](include/citrogx/mist.hpp) | Draw light with the stencil bits, and mist in a small target |
| [audit.hpp](include/citrogx/audit.hpp) | Keep the command lists for an examination |

### Add Doom materials or native scripts

The [Doom integration guide](docs/doom/README.md) covers PICA200 materials and map layers, then shows how to compile a fixed GZDoom package into ARM functions. The [operation inventory](docs/doom/operations.md) lists the ZScript, DECORATE and ACS operations used by the 3DS port. The adapter is optional. Game data and generated bodies stay in the port.

## The book

<p>
  <a href="docs/book/README.md"><img src="docs/images/book.webp" width="100%" alt="The cover and four pages from the CitroGX developer manual"></a>
</p>

The book shows how the 3DS draws a picture. It breaks down real frames from two games, one draw at a time.

| Part | Content |
| :--- | :--- |
| [The machine](docs/book/01-one-picture.md) | The PICA200 from the command list to the LCD, and what each part costs |
| [The engine](docs/book/11-architecture.md) | The records, the lists, the materials, the caches and the software PICA200 |
| [The effects](docs/book/21-fog.md) | Fog, toon light, shadows, bloom, occlusion, depth of field, water, refraction and mist |
| [The games](docs/book/33-woods.md) | Full frames of *Twilight Princess* and *The Wind Waker*, one draw at a time |
| [Appendices](docs/book/a-registers.md) | Registers, combiner equations, formats, GX to PICA200, functions and test results |

**[Download the 1.0 PDF](https://github.com/EstebanPdN/CitroGX/releases/download/v1.0/CitroGX-Engine-1.0.pdf)** or [read it online](docs/book/README.md).

## Compatibility

Recompile consumers for the new `Surface` layout. Native scene data stays at version 3.
N64 packs retain their separate version 2. The [HD renderer](hd) uses its own source-port
types. Keep their headers and the matching library together. The [migration guide](docs/techniques.md)
covers queue ownership, fallback choices, LCD formats and the lifetime of shared buffers.

## Repository

| Folder | Content |
| :--- | :--- |
| [include/citrogx](include/citrogx) | The public headers |
| [src](src) | The engine and its vertex programs |
| [hd](hd) | Optional Wind Waker scene renderer with compact and enhanced painters |
| [host](host) | The software PICA200 and the computer build |
| [examples](examples) | Scene examples, native port modules and pixel checks |
| [tests](tests) | Tests of the formats, the vertex programs and the pictures |
| [include/citrogx/ds](include/citrogx/ds) and [src/ds](src/ds) | Native Nintendo DS port modules and 3DS video queue |
| [tools/doom](tools/doom) | Build-time script conversion and ARM link checks |
| [include/citrogx/doom](include/citrogx/doom) | Materials, map passes and optional GZDoom hooks |
| [docs/book](docs/book) | The source of the book |

Read the [contribution guide](CONTRIBUTING.md) before you send a change.

## Use of AI

Everyone has explicit permission to let AI tools and agents access, clone and index this repository. You may provide CitroGX code and documentation covered by the MIT license to any AI system for context, training or fine-tuning. You may also use AI to adapt and reuse this material in new projects, including commercial ones, without asking for further permission. Keep the MIT copyright and permission notices in copies or substantial portions of the software. This permission excludes game images and third-party materials.

## License

EstebanPdN made CitroGX. This project was developed with the help of [OpenAI Codex](https://openai.com/codex/) and [Claude Code](https://claude.com/product/claude-code).

The engine, the examples and the text of the book have the [MIT license](LICENSE). The license excludes the game images. See [Origin and dependencies](THIRD_PARTY.md) for the sources and licenses.
