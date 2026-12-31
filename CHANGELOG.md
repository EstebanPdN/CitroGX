# Changes

## Unreleased

- Compile a fixed GZDoom package into native functions for ZScript, DECORATE and compact ACS. Check coverage and the linked ARM executable against the [operation inventory](docs/doom/operations.md).
- Use [Doom materials and map passes](docs/doom/README.md) for masked sprites, fog, HUDs and cell-aligned maps.
- Exercise native branches, rejected inputs and delayed ACS continuations with synthetic test data.

- Draw into a 128 × 128 RGBA8 layer, then reuse the result at integer scales.
- Update a range of rows in a 256 × 512 interface texture with the GPU transfer unit.
- Clamp a backwards clock sample to zero when checking GPU timeouts across cores.
- Add the optional `CITROGX_SHORT_QUEUE` build setting. Two command lists save 1,280 KiB of linear memory.
- Submit a single offscreen picture with `endOffscreenStep()` to read a menu without displaying it.
- Set a blend color or alpha per surface. Rebuild clients for the new `Surface` size. The model file format is unchanged.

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
