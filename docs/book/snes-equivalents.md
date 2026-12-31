# SNES operations on Nintendo 3DS

Use this index with [the integration guide](snes.md) and [ordered quads](quads.md).
It covers the paths identified in Starwing 3DS 2.0, revision 165. The source names
in the tables identify operations in that port. The **API** entries identify
reusable functions in [snes.hpp](../../include/citrogx/snes.hpp). They describe how to implement the same
operation in another port. Starwing also has its own implementations.

- **API** runs on ARM11 in the application. Names without a prefix in the SNES
  headers belong to `citrogx::snes`.
- **Port** owns the game state, data layout, timing and any game-specific algorithms.
- **PICA** receives register lists from `citrogx::QuadList`. The application
  submits the lists and owns the GX queue and its fences.

A native draw can involve all three. For example, the port computes a water
offset for each row. The API combines equal offsets into bands. PICA samples
the layer texture for those bands.

## Graphics memory and DMA

See [video.hpp](../../include/citrogx/snes/video.hpp) and
[tiles.hpp](../../include/citrogx/snes/tiles.hpp). Keep the game's video
memory separate from GPU allocations. A dirty bit tracks a change to source
data. The application must also clean the CPU cache before the GPU reads it.

| Operation | Native translation | Owner |
| --- | --- | --- |
| BGMODE, TM, MOSAIC | `VideoMode` extracts mode, main-screen enables, tile size, BG3 priority and mosaic size. Apply mosaic when producing samples. | API fields, port sampling |
| BGnSC, BGnNBA | `screenMap` gives base and dimensions. `characterWord` selects a character base. Both bases use words. | API |
| VMADD, VMAIN, VMDATA | Set `VramPort::word`, `step` and `afterHigh`. Call `write` for each low or high byte. Keep the counter across transfers. | API, port register latches |
| CGADD, CGDATA | `VideoMemory::colors` takes low-byte-first pairs. Use `ColorPort` for split writes. | API and port |
| OAM address and data | `VideoMemory::objects` writes a bounded byte range. Use `ObjectPort` for sequential port writes. | API and port |
| DMA channel enable and count | Service enabled channels in order. `transfer<Mode, Step>` advances, holds or decrements a bank-local source. A zero count transfers 65,536 bytes. | Port schedules, API copies |
| A-to-B destination patterns | The sink receives offsets from the first port. Modes 0, 2 and 6 repeat 0. Modes 1 and 5 alternate 0 and 1. Modes 3 and 7 repeat 0, 0, 1, 1. Mode 4 repeats 0, 1, 2, 3. | API |
| WRAM port and bitmap handoff | Copy contiguous spans only when mapping, overlap and side effects permit. Publish transfer completion and the updated pointers after the copy. | Port |
| Changed video data | `Changes::dirtyByte` tracks 32-byte VRAM blocks. `dirtyColor` tracks palette entries. The OAM flag covers both object tables. Refresh all dependent images before clearing a change. | API flags, port cache |
| CGRAM brightness and fades | `bgr555` expands each channel before applying brightness. `paletteRGBA8` converts a full range for repeated use. | API |
| Planar characters | `tileRGBA8`, `tileRGBA5551` or `tileFromPalette` expand 2, 4 or 8 bpp planes into an 8 × 8 Morton tile. Choose the palette base and treatment of local index zero. | API |
| Tilemap pages and entries | `mapOffset` wraps tile coordinates across 32-cell pages. `mapCell` extracts the character, palette, priority and flips. `quadrant` selects part of a 16 × 16 tile. | API |
| OBSEL and OBJ records | `readObject` combines the low and high OAM tables. `objectAddress` returns a **byte** address. Use `objectSize` for the square pairs. The port handles Y wrap and ordering. | API and port |

Use `writePlanar` for reverse conversion from a linear bitmap into 2, 4 or 8 bpp characters. Select column-major order for Super FX bitmap layouts or row-major order for conventional atlases.

## Layers, polygons and output

See [layers.hpp](../../include/citrogx/snes/layers.hpp),
[spans.hpp](../../include/citrogx/snes/spans.hpp),
[material.hpp](../../include/citrogx/snes/material.hpp) and
[quads.hpp](../../include/citrogx/quads.hpp).

| Operation | Native translation | Owner |
| --- | --- | --- |
| BGnHOFS, BGnVOFS, scanline IRQ and HDMA | Use `ScrollLatch` for paired writes and expand the line schedule into `ScanRow` values. `scrollAt` interpolates across wrap. Select the current value on a cut. | Port schedule, API interpolation |
| Mode 1 priorities | `worldOrder` moves the high BG3 plane according to the priority bit. Insert the required OBJ passes and HUD in painter order. | API order, port insertion |
| Mode 2 offsets | Supply row scrolls and column displacements in `Layer`. `scanBands` splits at texture wraps. `drawLayer` reserves and submits the resulting quads. | API → PICA |
| Panorama, slopes and affine effects | Extend the horizon and handle map-specific edges in the port. Use bands for discrete samples or supply all four UV pairs for an affine strip. | Port → PICA |
| Sprites, HUD strips and overlays | `imageQuad` places a source rectangle with scaling, flips and disparity. Upload changed atlas regions and retain stable ones. | Port cache, API → PICA |
| Polygon spans | `SpanRun` has a half-open Y range and two inclusive 8.8 X edges. Count with `spanQuads`, reserve four vertices per quad and call `writeSpans`. Join bands at row boundaries. | API → PICA |
| Lines | `SpanLine` includes both endpoints. `lineQuads` and `writeLine` handle the brush footprint and clipping. | API → PICA |
| Color pairs and dither | `SpanPalette::update` prepares the palette. `paint` sets vertex RGBA, palette coordinates and cell size. Bind `image()` and a repeating `checker` mask. | API → PICA combiner |
| Index zero and priority | Select `QuadView::replace` to erase a pixel in an intermediate target. Use source-over to reveal the lower layer on composition. | PICA |
| LCD format | `vertexColor` changes texture word order to vertex byte order. `center565` moves RGB inside each quantization bin before the final transfer. | API, GX transfer |
| Stereo | Use `QuadView::eye` for parallel shifts. For different silhouettes or screen-anchored dither, project and clip each view independently. | Port and PICA |
| Scaling and screen orientation | Set `rotated` for LCD targets. `crop4x3` maps a centered 256 × 224 crop to 320 × 240 using `QuadList::nearest` and a scratch texture. | API → PICA |
| Synchronization | `split` ends a segment before a transfer. Submit in order, wait for completion and finish the LCD swap before reusing buffers. | API, port and libctru |

## Super FX launch index

See [effects.hpp](../../include/citrogx/snes/effects.hpp) for scanline and window operations and [bitmap.hpp](../../include/citrogx/snes/bitmap.hpp) for indexed planes.

These are the 44 named destinations handled by the port's
`Wdc65816::Impl::launch_superfx`. A row can contain several destinations with
the same output type. The port translates a launch into a native operation.
Some launches return immediately because the later frame pass already has
the state it needs. None of these cartridge labels is a CitroGX entry point.

| Source operation | Native translation | Owner |
| --- | --- | --- |
| `MNOGRAD`, `MROTPLANET` | Use `constantRows` or `rotationRows`. The latter preserves the one-pixel asymmetry of the lower half. | API → `ScanRow` |
| `MTUNNELGRAD`, `MWIBBLETUNNEL`, `MWATER` | Use `tunnelRows`, `waterRows` with a slope, or `waterRows` with position zero. `tunnelPhase` and `tunnelOffsets` select vertical pages. | API, port tables |
| `MBHOLE`, `MNOISE`, `MLACED`, `MZIGZAG`, `MOSC` | Advance `TableMotion` with `tableRows` or hold a separate phase for `oscillationRows`. | API, port samples |
| `MCALLARCTAN16` | Use `heading` with a 256-word first-octant table. | API, port table |
| `MCROTWMATZXY16`, `MWMATROTP16` | Use `rotationZXY` and `transformQ15` with independently shifted products. | API, port sine values |
| `MINITDUST`, `MSHOWGRID` | Seed `DustSequence`, then project points with `projectWord`. The frame pass draws the dust or grid. | API, port state → PICA |
| `MALLROTZSORT`, `MDO_3D_DISPLAY` | The frame pass handles transforms, visibility, draw order and world geometry. Preserve that order through the span batches. | Port and API → PICA |
| `MSHOWOBJ3` | Capture the shape, pose, projection center and animation state at launch. Use the captured state for the model viewer. | Port |
| `MDECCLEAR`, `MDECRUNCH` | Clear the work area or decompress in reverse, apply the optional word offset and publish the new cursors. | Port |
| `MCLRMAPSCREEN`, `MCLRPEPPERSCREEN`, `MCLRBITMAPS2`, `MCLRBITMAPS3` | Use `clearRect` on the selected bitmap area. Apply the clear enable and choose the correct buffer first. | API and port |
| `MDRAWSPRITE32`, `MUSPRITE`, `MDRAWSPHERE` | Use `scaleObject` or `imageQuad` for sprites. `drawSphere` emits the visible hemisphere with wrapped UVs. Supply the texture and shading callback. | API, port shading |
| `MPRINTSTR`, `MPRINTCLIPPEDSTR`, `MFPRINTSTR`, `MSPRINTSTR`, `MGPRINTSTR` | Call `drawGlyph` or advance `TextCursor` with `drawStrip`. Keep the original font, clipping bounds and reveal timing in the port. | API and port |
| `MKRISDIVU3115`, `MCALCPERC` | Use `divideWords` or `wordPercent`. A zero divisor gives the all-ones sentinel. | API |
| `MPRTDECSTOP`, `MPRTPERC`, `MPRT2ZEROS`, `MSHOWPERCGRAPH` | Format the digits in the port. Use `drawStrip` and `fillBar` to repaint meters, including the empty tail. | Port formatting, API drawing |
| `MSHOWTEAMMATE`, `MSHOWTEAMMATE2`, `MCOPYFACE`, `MCOPYFACE2` | Use `fillBar` with the selected empty-meter rule. Capture speaking state separately for each dialogue channel. | API meter, port dialogue |
| `MCALC_CIRCLE`, `MBUMWIPE` | Call `circleWindow` or `wipeWindow`, then `windowBands` for visible intervals. Choose the affected layers in the application. | API and port |

## Word arithmetic and projection

Use [math.hpp](../../include/citrogx/snes/math.hpp) before writing vertices.
These functions run as compiled ARM11 arithmetic. Keep the camera convention
and tables of the source game.

| Operation | Native translation | Owner |
| --- | --- | --- |
| Word add, subtract, shift and halve | `wrap16`, `add16`, `subtract16`, `asr32` and `div2`. The last maps −1 to zero. | API |
| Table lookup and rotation | `sampleQ15` interpolates a caller-supplied periodic table. `mulQ15`, `transformQ15` and `composeQ15` shift each product before addition. Select wrapping for source math and saturation for interpolated poses. | API |
| Visibility and clipping | `facesViewer` accounts for depth signs. `clipNear` bisects a camera-space line and `clipScreen` clips a projected line. The port clips whole polygons. | API and port |
| Projection | `projectWord` uses focal length 256 and preserves the ratio of the two axes at saturation. `inwardShift` gives an integer-depth stereo offset. | API |
| Edge walking | `edgeStep8_8` uses a Q15 reciprocal. `advanceEdge8_8` corrects the narrow wrapped interval below zero. | API |
| CPU math registers | `multiply8` and `divide16by8` in video.hpp provide the unsigned results. The port controls register timing. | API and port |

## CPU, scripts and sound

[native.hpp](../../include/citrogx/snes/native.hpp) supplies contracts for code
that the application has already translated. The application supplies the
native routines, connects the bus and schedules the audio worker.

| Operation | Native translation | Owner |
| --- | --- | --- |
| Binary ADC and SBC | `binary<8>` and `binary<16>` return the value and N, Z, C and V flags. Select subtraction with the second template argument. Preserve the high accumulator byte in 8-bit mode. Decimal mode is outside this operation. | API and port |
| Entry points | Build a sorted table of `Entry` values for each image and width mode. `LinkedSites::enter` calls the bound function by cursor. It returns false without changing state on a miss. The port must stop and report the cursor. | API and port |
| 65C816 instructions and branches | Generate C++ blocks before the ARM build. Select a block by image, program counter and accumulator/index widths. Check mapped bytes for changed code. | Port |
| Calls, returns, task yields and interrupts | Preserve stack, flags, cycle accounting and the next instruction boundary. The strict build reports a missing target and stops. | Port |
| Address space and I/O | Map ROM and work RAM, retain the open-bus value and route device accesses to native services. Keep writes observable across task boundaries. | Port |
| Object, sprite and collision loops | Use a native kernel only when its input layout, code and remaining budget match. | Port |
| WORLD and map waits | Link map records to their compiled successors. Preserve the cursor, object handles, loop counters, waits and return stack. | Port |
| PATH, MOTHER and CIRCLE | Resolve immutable trajectory, spawn and transition vectors by source cursor at build time. Keep object state and effect parameters live. | Port linker, API entry contract |
| SPC700 driver | Compile reachable driver instructions and their clock costs before launch. Retain live audio RAM, timers, overlay uploads and restart state. | Port |
| CPU and APU ports | Keep input writes in an ordered queue. Use `AudioPorts::synchronize` before a dependent read, upload or snapshot. Publish all four latches only on success. | Port queue, API synchronization |
| Clock conversion | Use one `Clock<From, To>` per timeline. Save and restore the fractional remainder with the simulation state. | API and port |
| Audio DSP and playback | Process voice, echo and filter state, produce stereo PCM and feed the CSND ring buffers. The port selects a worker or synchronous mixing according to resources. | Port and libctru |
| Frame pacing and suspension | Keep simulation ticks separate from presentation and interpolation. Fence GPU work and audio before suspending. | Port and libctru |

The transfer helpers cover the A-to-B patterns above. Reverse DMA, full
cycle-accurate PPU behavior, arbitrary cartridge programs and audio sequencing
are outside this graphics API. The port supplies all models, palettes, script
inputs and effect tables.
