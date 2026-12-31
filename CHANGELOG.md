# Changes

## Unreleased

### Native operations for SNES source ports

- Added [reusable ARM11 and PICA200 operations](docs/snes.md) for planar tiles, maps, OAM priority, Mode 7, mosaic, windows, per-row effects and transfers.
- Added an independent eight-voice block mixer. The application supplies the sample bank and interpolation weights.
- Added a build-time tool for fixed tile overlays and a synthetic test suite for the host and 3DS.

### Raster API

- Added a C interface for packed triangle lists, two texture planes, offscreen passes and independent RGB565 displays.
- Added `cgxBlitTint` for opaque native textures. Adjacent blits of one texture can use different vertex colors in a single draw.
- Added RGB5 addition, subtraction and half intensity with per-pixel gates. A second material handles normalized targets that round to the nearest level.
- Added a 3DS test with synthetic LCD probes and an independent comparison of 65,536 pairs of colors and control bits.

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
