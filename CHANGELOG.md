# Changes

## Unreleased

- Document the [Fast3D equivalents](tools/n64/EQUIVALENCES.md). Add a host-only CMake target, expanded resource adapter, model matrix palettes, vertex edits, texture subranges, palette updates, explicit pixel states and an ordered collision visitor.
- Add native rectangle, transform and sprite helpers. Verify the example ELF excludes the host converter.
- Add a [build-time converter](tools/n64/README.md) for a subset of Fast3D, F3DEX and F3DEX2. The optional N64 sample uses generated triangles and rectangles on both LCDs.
- Add native N64 mesh draws, a PICA200 vertex program, six-stage combiners, state for dynamic draws and version 2 N64 packs. The existing scene file version stays unchanged.
- Add lower-screen draws, upper-screen retention and cancellation of an open step. Track the latest upper picture independently of lower-only updates.
- Keep caller geometry in the model cache key. Read only the used bytes in the last row of a cropped tile.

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
