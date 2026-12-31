# GBA operations on Nintendo 3DS

Use [`<citrogx/gba.h>`](../include/citrogx/gba.h) from C11 or C++20. Each header can also be included on its own. The helpers use caller-owned storage. The graphics calls use the [Canvas API](../include/citrogx/canvas.h) and the same PICA200 indexed draw sequence as the scene renderer.

A port has three jobs. Compile known control flow on the build machine. Convert packed assets once on import. During play, supply the visible state and geometry to the ARM11 and PICA200. No helper fetches ARM or Thumb instructions. There is no general-purpose GBA CPU or cartridge runner here.

## Where each operation runs

| Input or operation | Native equivalent | When |
| --- | --- | --- |
| Event entries, branch tables, callbacks and child contexts | [`compile_flow`, `trace`](../tools/gba_aot.py) follow declared successors, emit direct C calls and share equivalent blocks | Build |
| Text control positions among literal glyphs | [`sparse`](gba-flow.md) creates page masks. [`cgxGbaFlowFind`](../include/citrogx/gba/flow.h) selects a native function by position | Build and ARM11 |
| Animation loops, HUD frames, rewind records and rails | [`relative`](../tools/gba_aot.py) resolves signed strides. The port retains timing and frame data | Build |
| Track calls, returns, loops and waits | [`cgxGbaFlowCall`, `cgxGbaFlowReturn`](../include/citrogx/gba/flow.h) use the track's own stack. [`cgxGbaTrackDurations`](../include/citrogx/gba/support.h) converts validated MP2K duration fields | Import and ARM11 |
| Packed data references and type-0x10 compression | [`cgxGbaAssetOffset`, `cgxGbaUnpackLz10`](../include/citrogx/gba/assets.h) check source and output extents | Import |
| Halfword and word copies, fixed fills, scrolling map rows | [`cgxGbaCopy`, `cgxGbaFill`](../include/citrogx/gba/assets.h) and [`cgxGbaMoveRows`](../include/citrogx/gba/video.h) handle native buffers and overlapping copies | ARM11 |
| Key input, signed quotient and remainder, integer square root | [`cgxGbaKeyInput`, `cgxGbaDivMod`, `cgxGbaSqrt`](../include/citrogx/gba/support.h) | ARM11 |
| Display state, HBlank window edges, scroll, control and matrix writes | [`cgxGbaCaptureRows`](../include/citrogx/gba/video.h) consumes a contiguous field per scanline and captures 96 bytes per changed row | ARM11 |
| Text backgrounds, 32×32 map blocks, palette banks, flips | [`cgxGbaTextSample`](../include/citrogx/gba/geometry.h) returns the tile and local coordinates | ARM11 |
| BG2 and BG3 transforms, reference reloads, wrapping | [`cgxGbaReadMatrix`, `cgxGbaAffineSample`](../include/citrogx/gba/video.h) and [`cgxGbaAffineTile`](../include/citrogx/gba/geometry.h) preserve signed fixed-point coordinates | ARM11 |
| OAM shapes, double size, signed positions, 1D and 2D mapping | [`cgxGbaReadObject`](../include/citrogx/gba/video.h) and [`cgxGbaSpriteSample`](../include/citrogx/gba/geometry.h) handle affine and flipped objects. A box of 128 lines wraps from line 129. A 256-color tile keeps the low bit of its number only in the 1D mapping | ARM11 |
| BGR555 palettes, transparent index zero, 4 and 8 bpp tiles | [`cgxGbaPalette`, `cgxGbaTile4`, `cgxGbaTile8`, `cgxGbaTile8Bgr`](../include/citrogx/gba/tiles.h) write Morton-ordered RGBA5551 | ARM11 |
| Retained layers and dirty atlas slots | [`cgxGbaShareTile`, `cgxGbaDirtySpans`](../include/citrogx/gba/batches.h) track four owners and cover the dirty bitmap in at most two cache operations | ARM11 |
| Tile geometry, fixed-point UVs and shared indices | [`cgxGbaTileQuad`](../include/citrogx/gba/geometry.h) and [`cgxGbaQuadIndices`](../include/citrogx/gba/batches.h) produce four 16-byte vertices and six indices per tile | ARM11 and vertex shader |
| WIN0, WIN1, OBJ window, outside region and mosaic | [`cgxGbaWindowMask`, `cgxGbaMosaicSize`, `cgxGbaMosaic`](../include/citrogx/gba/video.h) select visible samples. An interval past the screen is empty. [`cgxGbaObjWindow`](../include/citrogx/gba/composite.h) writes coverage | ARM11 and stencil |
| Priorities and overlapping sprites | [`cgxGbaLayerKey`, `cgxGbaObjDepth`, `cgxGbaObjPriority`](../include/citrogx/gba/composite.h) select the nearest opaque sprite | ARM11 and depth |
| BLDCNT, BLDALPHA, BLDY, transparent objects and backdrop | [`cgxGbaPlanLayer`, `cgxGbaColorPaint`, `cgxGbaBackdrop`](../include/citrogx/gba/composite.h) select ordered color passes | Stencil, texture combiners and blender |
| Scanline bands, forced blank and list capacity | [`cgxGbaBand`](../include/citrogx/gba/composite.h) sets the scissor. [`cgxGbaDrawsFit`, `cgxGbaNextStrip`, `cgxGbaReduceStrip`](../include/citrogx/gba/batches.h) plan bounded submissions | ARM11 and PICA200 |
| Image transfer, filtering, channel order, readback and both LCDs | [`cgxCanvasUpload`, `cgxCanvasQuad`, `cgxCanvasReadback`, `cgxCanvasPresent`](../include/citrogx/canvas.h) | PICA200 and GX transfers |

## Record a frame

1. Start the canvas as described in [chapter 3](book/03-command-lists.md#a-canvas-for-indexed-2d-draws). Keep the GBA coordinate system until the final LCD transfer. Use the logical height of the image, typically 160, for OAM wrap and window tests. The height of a padded texture can be different.
2. Capture only the rows the producer filled. Supply a null patch for a uniform frame. In that case every line reads the first 96 bytes. For multiple disjoint writes per row, the application must assemble its own rows. A repeated reference write still reloads the affine origin.
3. Convert only changed tiles. Remove a slot from the eviction list on `CGX_GBA_FIRST_OWNER` and put it back on `CGX_GBA_LAST_OWNER`. Clean the dirty ranges in linear memory before submission. Keep dirtiness pending if a frame could not be sent.
4. Use a VRAM color target with D24S8 and a depth clear of zero. Bind the atlas and vertex buffer. Mark the object window first. Then draw sprite depth with a greater test. Use the same vertices for the color pass with an equal test. Ignore transparent texels in both passes.
5. Draw color from back to front, in descending layer key order. Mark a blendable backdrop with `cgxGbaBackdrop`. Stencil bit 2 stores object-window coverage. Bit 3 remembers whether the last visible layer can be a second blend target. Submit the passes of `cgxGbaPlanLayer` in order. The first pass preserves the old bit and the last one can change it. Reversing them can blend a pixel twice. A semitransparent object gets the brightness effect in the pass where it covers no second target.
6. Reserve command space before recording. Split a strip only before issuing its draws. Keep the same target and coordinates, wait for completion before reusing geometry, and clear only once. If one row cannot fit, report the error. Transfer the finished screen after the last strip. Skip the lower LCD transfer when its UI is unchanged.

### Draw one band

The example assumes a bound tile mesh, a viewport at the top of a 256-row texture, and a precomputed region mask. A zero pass count means this layer is hidden.

```c
#include <citrogx/gba.h>

bool drawBand(const uint16_t* indices, unsigned count, uint8_t mask,
              uint16_t control, uint16_t weights, uint16_t brightness) {
    CgxGbaBlend passes[2];
    unsigned n = cgxGbaPlanLayer(passes, 1, mask, false, control, weights, brightness);
    for (unsigned i = 0; i < n; ++i) {
        CgxPaint p = cgxGbaColorPaint(false, CGX_GBA_WINDOW_ANY, true, &passes[i]);
        if (!cgxGbaBand(&p, 0, 240, 32, 8, 160, 96, true) ||
            !cgxCanvasTriangles(&p, indices, count)) {
            return false;
        }
    }
    return true;
}
```

## Check the result

Build the checkout containing these headers with the [3DS toolchain](../README.md#build). Run `gba_native.3dsx` and press **A** to repeat. The [example](../examples/gba/main.cpp) compares every pixel of a 128×128 RGBA5551 readback. Its four quadrants check tile reversal, transparent stencil coverage, overlapping object priorities and second-target blending across alternating bands. **START** exits. The bottom screen reports the seven CPU checks and the GPU result. The host target `gba_contracts` runs the same CPU checks in C11.

Use `cgxGbaMix555` for an integer reference. PICA uses normalized weights and can differ by one channel step. An optional source bias and custom factors allow a port to correct a known palette and coefficient pair. There is no universal correction for every palette.

## What belongs in the application

The [flow compiler](gba-flow.md) accepts a port-defined graph. The application knows its record layouts, language banks, callbacks and save format. It must verify the edition of the input data before using a generated position table. The port also owns the asset container, compression policy, song mixer, audio device, touch layout, frame pacing and game-specific color corrections. The helpers cover the operations above, without a CPU interpreter, a timed DMA simulator, game assets or a software rendering fallback. They do not implement every GBA device, video mode or timing interaction.
