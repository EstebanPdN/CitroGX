# SNES operations in a native 3DS port

[Integration](#integration) · [Video](#video) · [Audio](#audio) · [Fixed overlays](#fixed-overlays) · [Verification](#verification)

This is the adoption guide for the operations used by the source port. The
ARM11 prepares drawing data and mixes samples. The PICA200 runs the vertex
program, tests pixels, combines planes and draws both LCDs. Source-specific
changes to control flow happen at build time.

## Integration

Link `CitroGX::CitroGX` as described in the [README](../README.md#add-the-engine-to-a-port).
Include [citrogx/snes.h](../include/citrogx/snes.h) in C or C++ on 3DS, or
include individual headers. The audio and scanline objects live in the
static library. Applications that never call them do not pull them into the
executable. The headers for CPU operations also work without libctru.

Start with one plane and one frame. Add the second plane and its color
operations after the tile map and object order are correct. Keep the game's
asset reader, timing, translated logic, local input mappings and save format
in the port. All input arrays are caller-owned.

| When | Input | Native replacement |
| --- | --- | --- |
| Build | Fixed 16-bit tile routines | [Fold known writes](#fixed-overlays) and emit tile data |
| Load | Tile sheets, palettes, sample banks | Prepare an atlas and an audio instance from local data |
| Game step | Scene state and changing parameters | Set typed values directly from compiled game functions |
| Frame | Windows, scrolls, matrices and object attributes | Prepare spans, sample rows and build packed quads on ARM11 |
| Draw | Geometry and plane controls | Submit ordered depth, stencil and TEV operations through [raster.h](../include/citrogx/raster.h) |
| Sound interval | Voice parameters and compressed samples | Render interleaved PCM on ARM11, then send it to the application's audio device |

## Video

### Memory and row effects

| Source operation | CitroGX equivalent | Units and constraints |
| --- | --- | --- |
| VRAM row or column copy | [`cgxSnesCopyWords`](../include/citrogx/snes/transfers.h) | Destination capacity, offset, stride and count are in 16-bit words. A 32-word stride moves down a 32-cell page. An unaligned source is allowed. |
| Fixed source and repeated word | `cgxSnesFillWords` | Preflight the entire interval before the first write |
| Low or high byte upload | `cgxSnesCopyLane` | Change one byte per word and preserve the other lane |
| Changed graphics slots | `cgxSnesUploadDirty` | One bit per slot. Combine adjacent runs across 32-bit boundaries. Failed and later runs stay dirty. |
| HDMA-style window, scroll and scale tracks | [`cgxSnesRows`](../include/citrogx/snes/rows.h) | Supply 1–256 visible rows and space for one extra state. A shorter track holds its last sample. |
| Custom scene bands and IRQ split | `cgxSnesRowAt`, `CgxSnesTracks.split` | Use a one-based split. Carry each resulting row into the next call when applying custom changes. |
| Window selectors | [`cgxSnesWindows`](../include/citrogx/snes/scanline.h) | Signed inclusive bounds in, up to five half-open spans out. Two windows support inversion, OR, AND, XOR and XNOR. |
| Color window | `cgxSnesComposition` | Convert clip, prevent, subtract, half, inside and blank to one of sixteen material indices |

Use direct arrays of values for row effects. A port can prepare one array for
the mirror scroll, a second for an aperture and two for zoom. Its own code
chooses frame timing and special cases. Preserve the row after the picture
when the next game step uses latched values. The transfer helpers operate on
staging memory. Use `cgxTransfer` for the actual GPU transfer. It
rejects an output below 64 × 64 pixels, because the transfer unit of a console can stop on it.

### Backgrounds and objects

| Source operation | CPU preparation | PICA200 result |
| --- | --- | --- |
| BG1, BG2 and BG3 in Mode 1 | [`cgxSnesMode1Depth`](../include/citrogx/snes/tiles.h) with the layer index, tile priority and BG3-front flag | Larger depth wins the GREATER test |
| 32/64-cell page layout | `cgxSnesScroll`, `cgxSnesMapAddress` and `cgxSnesTileAttributes` | Select the scrolled tile, palette and flip flags |
| 2, 4 or 8 bpp planar tiles | `cgxSnesTileAddress`, `cgxSnesPaletteBase`, `cgxSnesDecodeTile` | A reusable 8 × 8 Morton tile in RGBA8. Palette index zero is transparent. |
| Mosaic and clipped tiles | `cgxSnesTileIndex` resolves a point with both flips | Draw a constant sample across the clipped block. Restart at the next global block edge. |
| CGRAM | `cgxSnesRgba8` converts BGR555 and an alpha gate | Each component becomes 8n + 1 for later RGB5 arithmetic |
| Mode 7 | [`cgxSnesMode7Row`](../include/citrogx/snes/scanline.h) with signed 8.8 matrix, 13-bit coordinates, flips, optional border, mosaic and window spans | Sample palette indices on ARM11, then submit the plane as texture data. The GPU handles its objects and color operations. |
| OAM low and high tables | [`cgxSnesObject`](../include/citrogx/snes/objects.h), `cgxSnesObjectX` and `cgxSnesObjectRow` | Resolve 9-bit X and wrapping Y with camera offsets |
| Sprite size and row selection | `cgxSnesObjectSize`, `cgxSnesLineBudget`, `cgxSnesObjectColumns` | Use OAM order. Keep up to 32 objects and 34 eight-pixel columns per row, or opt out. |
| Object tile, palette and priority | `cgxSnesObjectTile` | Apply bank selection, tile order, per-tile flips, depth and math eligibility |
| Transparent sprite behind a background | [`cgxSnesPlanes`](../include/citrogx/snes/planes.h) and `cgxSnesQuad` | Alpha test discards transparent texels. The first opaque object claims stencil bit zero even on depth failure. |
| Decorative extensions | `mark[0]`, `mark[1]`, `markedObject` and `decoration` | Stencil bit one protects the visible layer without changing sprite ownership |

Tile addresses and bank offsets count **16-bit words**. Decode a complete
tile from 4 × bpp contiguous words and a palette of 2^bpp entries. Handle a
bank crossing in the caller. Mode 7 takes 16,384 words containing the map in
the low byte and the palette indices in the high byte. Its output is a row
of indices. Cache it only while the map, palette, dimensions and row state
remain valid. The square object-size helper follows the port's approximation
for modes 6 and 7. Ports with rectangular objects can supply separate width
and height to the lower-level helpers. The port decides which Y values hide
objects.

### Draw order

1. Open gfx with double-buffered RGB565 displays. Call `cgxInit` before the
   first frame and give the raster API exclusive use of the GX queue.
2. Prepare an inactive set of linear vertices and atlas texels. Each quad
   needs six 16-byte vertices. Use `cgxSnesQuad` with unshifted priorities.
   Pixel coordinates are top-left based. UVs are in units of 1/4096.
3. Clean changed input ranges. Call `cgxBegin` before reusing the previous
   frame's inputs. It waits for the preceding completion callback.
4. Use `cgxTarget` to select an RGBA8 plane. Clear its D24S8 surface to
   zero. Draw a backdrop, the backgrounds and then objects. Repeat for the
   second plane with a fresh clear. Both passes can share a depth allocation.
5. Select an RGBA5551 result with no depth attachment. Bind the two planes
   to units 0 and 1 and draw each visible span using its [RGB5 material](../include/citrogx/rgb5.h).
   Draw the interface afterward with the color-only UI material.
6. Select each changed LCD with `cgxScreen`. Apply the four-bit brightness
   with `cgxSnesBrightness` and `cgxBlitTint`. Black overrides intensity.
   Adjacent quads can have different tints within one draw.
7. Pair every successful begin with `cgxEnd`, including on a failed draw.
   A rejected recording is discarded. Wait for completion before releasing
   any borrowed buffer. Finish with `cgxShutdown`.

The [plane test](../tests/snes_planes.c) is a short example of the draw
order and a real readback. The [RGB5 test](../tests/rgb5.c) shows how to
choose the quantization policy. Plane A alpha 255 enables arithmetic.
Plane B alpha 255 permits halving. Use 127 to clear a gate. The material
implements add, subtract, half intensity, clipping and bypass, including
averaging before saturation. See the [six TEV stages](book/03-command-lists.md#keep-five-bit-arithmetic-exact)
for the rounding correction.

## Audio

[`CgxSnesAudio`](../include/citrogx/snes/audio.h) is an independent eight-voice
mixer. It has no graphics or playback device dependency. One thread owns
each instance. Supply a mutable 65,536-byte source bank and a separate PCM
destination. Keep the bank and state alive across render calls.

| Source operation | Native control |
| --- | --- |
| Sample directory and source selection | Set `directory` and call `cgxSnesAudioPatch` for the instrument and ADSR/GAIN fields |
| Pitch and pitch modulation | `cgxSnesAudioPitch` uses a 14-bit step in 1/4096-sample units. `cgxSnesAudioRoute` selects modulation and noise. |
| Key-on and key-off | `cgxSnesAudioStart` and `cgxSnesAudioRelease` take voice masks |
| Noise | `cgxSnesAudioNoiseRate` sets the rate. Voice zero has no preceding voice for pitch modulation. |
| Voice pan and master volume | Use signed left and right `pan` gains and signed `master` gains |
| Echo, delay, FIR and feedback | `cgxSnesAudioSend`, `cgxSnesAudioDelay`, eight signed `taps`, `feedback`, `wet` and `writeDelay` |
| BRR, loops and saturation | `cgxSnesAudioRender` returns interleaved 32 kHz stereo PCM and an optional mask of ended sources |
| Interpolation | Supply a 256 × 4 signed Q11 kernel, or pass NULL for direct sampling |

Call the renderer for the number of frames before the next control change.
It divides long intervals into blocks of up to 64 frames and shortens them
when echo writes overlap sample reads. The port owns event timing, bank
selection, checkpoint serialization and delivery to NDSP. The [silent
vectors](../tests/snes_audio.c) use generated impulses and compare block
rendering with one-frame calls.

## Fixed overlays

Use [`compile_overlay`](../tools/snes/overlays.py) **on the build machine**.
Provide a sparse mapping of byte addresses, the entry point, initial register
constants, data bank and an even half-open output interval. It returns final
word-index/value pairs and a set of consumed instruction addresses. Package
the pairs as data. No program counter, instruction stream or CPU interpreter
is included in the 3DS library.

| Fixed-path input | Build-time result |
| --- | --- |
| LDA, LDX, LDY and TAX, TXA, TAY, TYA | Propagate known 16-bit values |
| INC, DEC, INX, DEX, INY, DEY, CLC, SEC, CLV, ADC, AND and ORA | Fold supported binary arithmetic, masks and carry |
| STA, STX, STY and STZ | Retain the final value at each destination word |
| Absolute JSR, RTS and JMP | Inline the known path and check call depth, cycles and bank boundaries |

Only the addressing forms in the tool's operand table are accepted. Reads
require known values for both bytes. Unknown RAM, dynamic control flow,
unsupported operations, incomplete words or writes outside the declared
map stop conversion. Keep game-specific file parsing and screen indexing
in the port. [Four synthetic conversions and ten failure cases](../tests/snes_overlays.py)
produce test data during the build.

## Verification

Run `snes.3dsx` in Azahar and press START to exit. Each of the nine rows
reports its own result. The portable suite covers tiles, object limits,
row tracks, windows and affine sampling, transfers, audio and precomputed
overlays. The 3DS adds stencil readback and 65,536 RGB5 comparisons.
Run `raster.3dsx` for LCD orientation, alpha, tint and margins.

These operations cover the behavior exercised by the source port. A full
65C816 or SPC700 instruction set, arbitrary register programs, hardware
cycle timing, all PPU modes and game-specific dialogue or randomizer
languages are outside this API. Translated game functions, scene IDs,
authored maps, rules, saves and asset files stay with the
application.
