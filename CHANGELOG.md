# Changes

## 1.1.0 — Unreleased

[Choose a renderer](docs/techniques.md) · [Compatibility and validation](docs/validation.md)

### Selectable scene techniques

- Add the optional `CitroGX::HD` renderer with compact and automatic profiles. Choose material lighting, a directional light or additional lamps. Select silhouettes, cached sun maps, a combination or no shadows.
- Share the Wind Waker renderer's conservative visibility, painted lighting, shadow atlas, filtering worker, mist, projection queries and frame timing. Stop the worker before returning map memory.
- Protect GSP ownership across the two scene backends, both C queues and DS video. Test refusal of a second start and repeated handoff.
- Run separate device checks for the scene profiles, light maps and queue ownership.

- Blend two shadow resolutions on opaque receivers and keep off-camera casters in the light window.
- Generate normals across draw matrices and approximate a directional light around a local origin.
- Limit the last level of tall ETC1 textures with the optional ImageGuardMip flag.
- Recompile callers for Surface::blendAlpha. Native asset format 3 stays unchanged.

### DS, GX and native scripting

- Add [CitroGX::DS](docs/ds.md) for ARM11 arithmetic and PCM mixing, layers, lighting, projection and PICA200 submission to both screens.
- Draw changing 4-bit and 8-bit text surfaces as color rectangles with palette banks, flips and scrolling.
- Prepare DS models, textures, controls, sequences and PICA vertex uploads at build time. Include synthetic cases for each module.

- Add a [GX source adapter](docs/gx.md) with a per-call migration table, bounded geometry blocks, image conversion, transform helpers and precomputed PICA200 material and raster banks.
- Compile all 35 [Lua 5.0 instructions](docs/lua50-aot.md) to C++ control flow and port-supplied operations, including captured variables and generic iterators. Add [fixed-capacity callbacks and references](docs/lua50-host.md), an optional source exporter and CMake support for multiple banks.
- Bind stream zero together with the indexed draw and share [quad indices](docs/book/03-command-lists.md#resident-draws-and-indexed-quads) across batches.
- Close a complete render list or its borrowed tail with `Words::finishDraws()`. The final packet accounts for the length of the prefix.

- The compiler prepares [draw packets](include/citrogx/packets.hpp), register masks, texture combiners and brightness levels. Indexed and array draws fill only two words after copying the selected packet.
- Reject a nonfinite movement component before ARM fixed-point conversion. Run the contract tests on 3DS with `CITROGX_3DS_CONTRACTS`.
- Nintendo DS ports can use [ds.hpp](include/citrogx/ds.hpp) to prepare brightness and fog colors and fit W-buffer fog to the 128 intervals of the PICA200.
- Ports that manage their own GPU queue can append the engine’s triangle draws to an existing PICA200 list with [commands.hpp](include/citrogx/commands.hpp). The writer also accepts uniform rows in GPU order and repeated writes to one register. See [Chapter 3](docs/book/03-command-lists.md).

### GBA and Canvas

- Add optional [GBA helpers](docs/gba.md) for scanline tables, affine backgrounds, sprites, palettes, tile maps, memory transfers and composition. The [3DS example](examples/gba/main.cpp) checks the CPU operations and reads back a four-part picture.
- Add a [build-time compiler](docs/gba-flow.md) for port-defined branches, loops, calls and sparse text controls. A C11 host target and the 3DS example exercise the same generated functions.

- Add a [2D canvas](docs/book/03-command-lists.md#a-canvas-for-indexed-2d-draws) for native indexed draws, stencil masks and independent LCD transfers. The 3DS example verifies six results by reading back generated images.

### Native operations for SNES source ports

- Added [reusable ARM11 and PICA200 operations](docs/snes.md) for planar tiles, maps, OAM priority, Mode 7, mosaic, windows, per-row effects and transfers.
- Added an independent eight-voice block mixer. The application supplies the sample bank and interpolation weights.
- Added a build-time tool for fixed tile overlays and a synthetic test suite for the host and 3DS.

### Raster and ordered drawing

- Added a C interface for packed triangle lists, two texture planes, offscreen passes and independent RGB565 displays.
- Added `cgxBlitTint` for opaque native textures. Adjacent blits of one texture can use different vertex colors in a single draw.
- Added RGB5 addition, subtraction and half intensity with per-pixel gates. A second material handles normalized targets that round to the nearest level.
- Added a 3DS test with synthetic LCD probes and an independent comparison of 65,536 pairs of colors and control bits.
- Add [optional SNES headers](include/citrogx/snes.hpp) for compiled ports. The [equivalence index](docs/book/snes-equivalents.md) covers 44 Super FX destinations, the video registers used by the port, transfers, timing and audio handoff.
- Add [Night train](examples/snes/main.cpp), a generated scene with a full stereo LCD comparison, and shared ARM and host contract checks.

- Add ordered quad lists for a caller-owned GX queue. The new path supports a palette and mask, alpha replacement, stereo replay and two-pass pixel-center sampling. See [Ordered quads](docs/book/quads.md).
- Add the [postcard](examples/quads/main.cpp) with command bounds checks and LCD readback for both eyes.

### Displays and Fast3D

- Add optional 400 × 240 and 320 × 240 output with `startDual()`, `selectScreen()` and `captureBottom()`. The existing `start()` leaves the lower LCD to the application. The native data format stays at version 3.
- Add the `dual_screen` example with touch input and tests for paired output on the software PICA200.
- Document the [Fast3D equivalents](tools/n64/EQUIVALENCES.md). Add a host-only CMake target, expanded resource adapter, model matrix palettes, vertex edits, texture subranges, palette updates, explicit pixel states and an ordered collision visitor.
- Add native rectangle, transform and sprite helpers. Verify the example ELF excludes the host converter.
- Add a [build-time converter](tools/n64/README.md) for a subset of Fast3D, F3DEX and F3DEX2. The optional N64 sample uses generated triangles and rectangles on both LCDs.
- Add native N64 mesh draws, a PICA200 vertex program, six-stage combiners, state for dynamic draws and version 2 N64 packs. The existing scene file version stays unchanged.
- Add lower-screen draws, upper-screen retention and cancellation of an open step. Track the latest upper picture independently of lower-only updates.
- Keep caller geometry in the model cache key. Read only the used bytes in the last row of a cropped tile.
- Resolve the eight N64 shader modes at build time with `startSpecialized()`. Keep the original smaller upload with `start()`.
- Support matched trilinear RGBA16 tile pairs as a native two-level mip chain. Other active LOD cases continue to block export.

### Doom and private drawing

- Compile a fixed GZDoom package into native functions for ZScript, DECORATE and compact ACS. Check coverage and the linked ARM executable against the [operation inventory](docs/doom/operations.md).
- Use [Doom materials and map passes](docs/doom/README.md) for masked sprites, fog, HUDs and cell-aligned maps.
- Exercise native branches, rejected inputs and delayed ACS continuations with synthetic test data.

- Draw into a 128 × 128 RGBA8 layer, then reuse the result at integer scales.
- Update a range of rows in a 256 × 512 interface texture with the GPU transfer unit.
- Clamp a backwards clock sample to zero when checking GPU timeouts across cores.
- Add the optional `CITROGX_SHORT_QUEUE` build setting. Two command lists save 1,280 KiB of linear memory.
- Submit a single offscreen picture with `endOffscreenStep()` to read a menu without displaying it.
- Set a blend color or alpha per surface. Rebuild clients for the new `Surface` size. The model file format is unchanged.

### ARM11 and validation

- Share the ARMv6 register packing path between both scene renderers. Copy aligned runs of uniform rows with LDMIA and STMIA. Keep an unaligned fallback.
- Convert pairs of GBA palette entries together. Use a 512-byte table for SNES brightness. Compare the optimized and scalar paths with generated data.
- Add the 1.1 roadmap, build matrix, updated manual and on-device test programs. The pull request build includes the 3DSX examples and checks.

## [1.0](https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0) - 2026-12-28

First public release. This edition replaces the original two-example build of 1.0 (`7ea3240`).

### Engine

- A worker thread changes the draws of a step into PICA200 command lists.
- Models, batches and interface layers. Tests with boxes remove what the camera does not see.
- Two pictures for each step. The engine calculates the first one from the poses of two steps.
- Materials with six combiner stages. The compiler rejects a look that the chip cannot run, and names the rule.
- Stencil operations, silhouettes, copies of the screen and depth questions.
- A cache of textures and models in VRAM.
- The time of each picture and of each draw, and a report if the GPU stops.

### Effects

- `post()` adds bloom, corner shade and light above white to the full screen. The passes read the color and the depth in place. See [post.hpp](include/citrogx/post.hpp).
- Mist in a small target.

### Tests on a computer

- [host](host) builds the engine and the examples for a computer. A software PICA200 reads the same command lists as the console.
- 33 tests compare the pixels of pictures, 21 tests check formats and words, and 13 tests check the vertex programs.
- GitHub also runs all four examples on a computer and builds them for the 3DS. The host programs reject invalid step counts and scales.

### Examples and book

- Four examples: `triangle`, `cube`, `materials` and `effects`. They use no game data.
- A [developer manual](docs/book/README.md) with 36 chapters and eight appendices.

### Changes since the first build

- `start()` has a second argument. It reserves 320 KiB of VRAM for bloom and corner shade.
- `Surface`, `Pose` and new objects from `keep<T>()` have default values.
- The first draw clears the color, the depth and the marks. We removed `Numbers::clearMs`.
- `emptyPicture()` also sets the marks to 0.
- `copyPicture()` makes draws in the list and does not divide it. `Copy::Soft` has the format RGBA8, because the console writes incorrect pixels in RGB8.
- The engine waits for the GPU when the system goes to the HOME Menu or closes the lid.
- White stays 255 in a color of a vertex. Before, it became 254.
- A silhouette keeps the alpha of an opaque draw.
- The camera between two steps keeps its scale, and the level bias stays in the range of the register.

This version uses native data format 3. It has no GX translator and no converter for the files of a game.
