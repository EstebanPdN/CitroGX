# Port GX calls to native C++

[Context](../include/citrogx/gx/context.hpp) is an optional C++20 adapter for the 85 source calls in the reference port. The names help migrate call sites. The signatures, handles and memory layout are specific to CitroGX. There is no binary GX entry layer or runtime FIFO decoder.

## Choose an integration

1. For a renderer that already owns a queue, start with [geometry](gx-geometry.md), [state](../include/citrogx/gx/state.hpp), [transforms](../include/citrogx/gx/transform.hpp) and [material and raster banks](gx-state.md). Assign source handles to real resources in the application. Build [native packets](book/03-command-lists.md#resident-draws-and-indexed-quads) and keep the queue responsible for fences.
2. To preserve familiar source names, instantiate `citrogx::gx::Context<MyBackend> context(backend)`. The [executable example](../tests/gx_context_contract.hpp) calls every entry point with a recording backend. Replace the recorder with your renderer. The context borrows the backend. A deferred backend must copy the state it needs and keep resources alive through completion.
3. Use `stage(out, i, unit, literal)` to select precomputed material words. Resolve a single literal and physical unit first. Check the return value and the [expression limits](gx-state.md). For exact output accept only `AlphaRoute::Single` from `raster(out)`. Decide explicitly how to handle rejected combinations before appending commands.

The application supplies `draw`, `block`, `present`, `palette`, `invalidateVertices`, `busy`, `fence`, `completed` and `wait`. A recorder verifies argument delivery only. GPU output depends on the renderer, its shaders, memory visibility, texture uploads and frame scheduling. A block carries vertex records. State changes while building a block take effect immediately and are never replayed as instructions.

## Prepare images

Use [texture::decode](../include/citrogx/gx/texture.hpp) for I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, CI4, CI8, CI14X2 or CMPR. Provide full source tiles including edge padding, a separate RGBA buffer of at least `4 * width * height` bytes and native-endian palette words for indexed images. Missing palette entries read as a zero word. Dimensions range from 1 to 1024.

[texture::pack](../include/citrogx/gx/tiles.hpp) selects RGBA8, RGBA4, RGBA5551, RGB565, LA8 or LA4 at compile time. Supply a disjoint target with matching pixel width and power-of-two dimensions from 8 to 1024. Both capacities are in bytes. The packer flips vertically, tiles and zero-pads the result. Prepack fixed assets offline where possible. Dynamic data preparation still uses CPU time.

## Read the inventory

| Route | Entries | Responsibility |
| --- | ---: | --- |
| Native | 30 | CitroGX computes the result, prepares data or selects PICA words. |
| State | 28 | The context stores settings that the application must consume. |
| Backend | 9 | The context calls a typed method on the application backend. |
| Limited | 16 | A subset, different counter or additional rendering path is necessary. |
| Unsupported | 2 | The requested feature has no implementation here. The call reports the limit. |

[Inventory check](../tests/port_inventory.py) compares these rows with the public methods and their contract calls. This measures API coverage. It cannot establish visual equivalence.

## Device and progress

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXInit` | Native | Reset the context to its native defaults. Device initialization stays with the caller. |
| `GXGetGPStatus` | Backend | Return backend busy state, rejected submissions and the last completed token. |
| `GXGetOverflowCount` | Limited | Count rejected draws, blocks, copies and failed block finalizations. |
| `GXSetMisc` | Unsupported | Return false for legacy FIFO tuning requests. |
| `GXResetWriteGatherPipe` | Limited | Abandon the active block without submitting it. |
| `GXSetDrawSync` | Backend | Issue a 16-bit fence token. |
| `GXReadDrawSync` | Backend | Read the last completed token. |
| `GXDrawDone` | Backend | Wait for queued work. |
| `GXSetGPMetric` | Limited | Enable software submission counters. |
| `GXClearGPMetric` | Native | Clear counters, preserving the measurement switch. |
| `GXReadXfRasMetric` | Limited | Return accepted draws, vertices, indices and copies. Hardware timing is unavailable. |
| `GXSetDither` | Unsupported | Accept disabled dithering. Enabling returns false. |

## Geometry and transforms

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXSetVtxDesc` | State | Record the attribute source kind. |
| `GXClearVtxDesc` | State | Reset descriptors to direct positions. |
| `GXSetVtxAttrFmt` | State | Set count, type and fractional bits in one of eight layouts. |
| `GXSetArray` | State | Associate an attribute with a 32-bit handle and stride. |
| `GXInvalidateVtxCache` | Backend | Invalidate backend vertex data. |
| `GXBegin` | Backend | Check a complete typed batch before calling draw. Use the block writer when recording. |
| `GXSetTexCoordGen2` | State | Store generation source, function, matrices and normalization. |
| `GXSetNumTexGens` | State | Set up to eight generators. |
| `GXLoadPosMtxImm` | Native | Copy three position rows with a checked row offset. |
| `GXLoadNrmMtxImm` | Native | Extract and store the upper 3 × 3 from the supplied 3 × 4. |
| `GXSetCurrentMtx` | State | Select a complete three-row position matrix. |
| `GXLoadTexMtxImm` | Native | Copy two or three rows to the main or post bank. |
| `GXSetProjection` | Native | Extract six projection coefficients from a 4 × 4. |
| `GXSetViewport` | State | Record the rectangle and depth range. |
| `GXSetViewportJitter` | Native | Offset the top by half a pixel on field zero. |
| `GXSetScissor` | State | Store the clip rectangle in source units. |
| `GXSetCullMode` | Native | Select face culling. Mode 3 skips surface draws in the context. |

## Display

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXAdjustForOverscan` | Native | Adjust display dimensions and origin with bounds checks. |
| `GXSetDispCopySrc` | State | Set the source rectangle. |
| `GXSetDispCopyDst` | State | Set destination dimensions. |
| `GXSetDispCopyYScale` | Native | Compute fixed-point scale and output lines. |
| `GXSetCopyClear` | State | Set RGBA and 24-bit clear depth. |
| `GXSetCopyFilter` | State | Copy seven vertical taps or restore the default with nullptr. |
| `GXSetDispCopyGamma` | State | Pass the requested gamma to presentation. |
| `GXCopyDisp` | Backend | Hand display state and the clear flag to present. |

## Lighting and channels

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXInitLightAttnK` | Native | Store three distance coefficients. |
| `GXInitLightSpot` | Native | Compute angular attenuation from cutoff and spot mode. |
| `GXInitLightPos` | Native | Set position. |
| `GXInitLightDir` | Native | Store the negated source direction. |
| `GXInitSpecularDir` | Native | Compute distant position and normalized half vector. |
| `GXInitLightColor` | Native | Set RGBA. |
| `GXLoadLightObjImm` | State | Load one of eight light slots using a one-bit mask. |
| `GXSetChanAmbColor` | Native | Update ambient RGB, alpha or both. |
| `GXSetChanMatColor` | Native | Update material RGB, alpha or both. |
| `GXSetNumChans` | State | Select zero to two channels. |
| `GXSetChanCtrl` | State | Set source, mask, diffuse and attenuation on single or paired channels. |

## Textures and palettes

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXGetTexBufferSize` | Native | Sum complete source tiles over the requested number of levels. |
| `GXInitTexObj` | Native | Build a sampler and image descriptor from a handle. |
| `GXInitTexObjCI` | Native | Validate an indexed format and palette slot. |
| `GXInitTexObjLOD` | Native | Quantize levels to sixteenths and bias to thirty-seconds. |
| `GXLoadTexObj` | State | Store the descriptor in one of eight source map slots. |
| `GXInitTlutObj` | Native | Check the palette format and entry count. |
| `GXLoadTlut` | Backend | Hand off a palette and advance the texture epoch on success. |
| `GXInvalidateTexAll` | State | Advance the epoch for backend caches. |

## Indirect texturing

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXSetIndTexMtx` | State | Record a 2 × 3 matrix and signed exponent. |
| `GXSetIndTexCoordScale` | State | Store the horizontal and vertical shifts. |
| `GXSetIndTexOrder` | State | Associate an indirect stage with a coordinate and map. |
| `GXSetNumIndStages` | Limited | Store up to four indirect stages. The single-pass bank rejects active indirection. |
| `GXSetTevDirect` | Native | Reset a stage to direct sampling. |
| `GXSetTevIndWarp` | Limited | Record the warp parameters. A backend must implement the offset sampling. |

## Texture environment

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXSetTevOp` | Limited | Expand five common modes into source inputs. Check stage selection separately. |
| `GXSetTevColorIn` | Limited | Update RGB inputs and recompute the bank identifier. |
| `GXSetTevAlphaIn` | Limited | Update alpha inputs and recompute the bank identifier. |
| `GXSetTevColorOp` | Limited | Record RGB arithmetic. The bank requires clamped addition without bias or scaling into the previous result. |
| `GXSetTevAlphaOp` | Limited | Apply the same restriction to alpha arithmetic. |
| `GXSetTevColorS10` | State | Store signed components for the backend. |
| `GXSetTevKColor` | State | Set one of four constant colors. |
| `GXSetTevKAlphaSel` | State | Store the alpha selector for literal resolution. |
| `GXSetTevKColorSel` | State | Store the RGB selector for literal resolution. |
| `GXSetTevSwapMode` | Limited | Store the raster and texture swaps. The bank requires slot zero. |
| `GXSetTevSwapModeTable` | Limited | Record a channel permutation. The bank requires identity in slot zero. |
| `GXSetTevOrder` | State | Bind a coordinate, map and channel to a source stage. |
| `GXSetNumTevStages` | Limited | Accept one to six active stages. Split longer programs in the application. |

## Rasterization

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXSetAlphaCompare` | Limited | Use [exact selection](gx-state.md#select-an-exact-alpha-comparison) when representable. Inspect AlphaRoute before drawing. |
| `GXSetBlendMode` | Native | Select a precomputed blend or logic operation when binding raster state. |
| `GXSetColorUpdate` | Native | Select the RGB write mask. |
| `GXSetAlphaUpdate` | Native | Select the alpha write mask. |
| `GXSetZMode` | Native | Select reversed depth comparison and depth writes. |
| `GXSetZCompLoc` | State | Record the requested timing of the depth comparison. |
| `GXSetPixelFmt` | Limited | Record both formats. The raster bank uses the destination alpha convention. |

## Resident blocks

| Entry point | Route | Behavior |
| --- | --- | --- |
| `GXBeginDisplayList` | Native | Open a bounded writer for triangles or strips. |
| `GXEndDisplayList` | Native | Return the finalized block length or zero on failure. |
| `GXCallDisplayList` | Backend | Validate the native records and submit a view to the backend. |
