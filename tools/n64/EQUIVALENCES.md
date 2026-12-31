# Fast3D to PICA200

[Build and integration](README.md) · [Converter API](fast3d.hpp) · [Native draw API](../../include/citrogx/n64.hpp)

Use this table to choose where each operation belongs. The host reads the original words once. A 3DS program selects prepared data or makes a typed draw. It links no Fast3D reader.

## 1. Static commands

The following table covers the **28 command IDs** observed in the port's stock display-list resources. The first five IDs belong to the expanded resource encoding. They are separate from the standard microcode. Feed only those IDs to [expanded](expanded.hpp), with the reference supplied separately by the port. Pass normal F3DEX commands through unchanged.

| ID | Source operation | Result or action |
| --- | --- | --- |
| 20 | Referenced texture image | Preserve format, size and width, resolve the image on the host |
| 31 | Referenced list | Call or tail branch with the same vertex cache and render state |
| 32 | Referenced vertices | Resolve the byte offset and the independent cache slot range |
| 33 | Resource marker | Consume the reference, emit no GPU work |
| 42 | Referenced light | Select the light slot and the ambient or directional subrecord |
| B1 | Two triangles | Emit two ordered index triples |
| B5 | Packed quadrangle | Read four indices from the second word, emit ABC and ACD |
| B6 | Clear geometry mode | Remove flags, including the source-specific cull bits |
| B7 | Set geometry mode | Select shading, normals, reflection, culling and depth policy |
| B8 | End list | Return to the caller or finish the model |
| B9 | Other mode low | Update only the selected depth, blend or alpha-test bits |
| BA | Other mode high | Update only the selected cycle, sampler or palette bits |
| BB | Texture | Preserve S/T scale and tile selection. An inactive LOD level does not request mipmaps. [Matched trilinear pairs](README.md#authored-trilinear-pairs) use one native mip chain |
| BC | Move word | Set light count or signed fog factors. Fixed-point perspective normalization has no GPU work |
| BF | One triangle | Emit one index triple after resolving vertex slots. In Fast3D, the flag selects the vertex of a flat triangle |
| C0 | RDP no-op | No output |
| E6 | Load sync | Ordering in the offline texture upload sequence |
| E7 | Pipe sync | Ordering in the offline state sequence |
| E8 | Tile sync | Ordering in the offline tile sequence |
| F0 | Load TLUT | Track individual RGBA5551 or IA16 entries. CI4 selects a bank, CI8 selects individual entries |
| F2 | Tile size | Bounds, texel origin and texture coordinate offsets |
| F3 | Load block | Copy a range into the host texture memory image. Partial writes preserve adjacent data. With a line step of zero, the halves of the odd rows are already exchanged in the data. The converter puts them back |
| F5 | Set tile | Format, stride, address, palette, wrap, mirror, clamp, mask and shift |
| F6 | Fill rectangle | Use `Converter::rectangles` to obtain a box for a native fill or depth clear |
| F7 | Fill color | Keep the fill word with the rectangle. The producer selects the target format |
| F8 | Fog color | Material or per-draw fog color and a final combiner stage |
| FA | Primitive color | Material-owned color or per-draw primitive binding |
| FC | Combine | One or two cycles reduced to at most six PICA200 texture environment stages. One-cycle mode reads the second half |

The standard readers also accept direct list, vertex, light and texture addresses. Fast3D triangle indices use units of ten. F3DEX and F3DEX2 use units of two. F3DEX2 has its own vertex, triangle, geometry, matrix, list and end opcodes. Its two-word quadrangle retains both ordered triangles. A packed B5 with zero payload in the first word uses the four-corner convention above.

## 2. Native game producers

Most dynamic drawing code in a port has access to the intended values before it would create a display list. Use the equivalents here directly. Each row states what the library supplies and what the caller controls.

| Source call or family | Native equivalent | Caller responsibility |
| --- | --- | --- |
| `gSPDisplayList`, branch, offset, end | `Converter::list`, `n64::draw` | Supply an entry address and the state inherited from earlier lists |
| `gSPVertex`, `gSP1Triangle`, `gSP2Triangles`, quadrangle | Prepared model parts or `vertices<N64Vertex>` and the indexed draw overload | Supply dynamic vertices when a list contains only indices |
| `gSPModifyVertex` | Bake S/T or unlit RGBA edits at import. S and T are divided by the texture scale | Supply screen-position changes as dynamic vertices |
| `gSPMatrix`, `gSPPopMatrix`, push, multiply | [ModelStack and compose](../../include/citrogx/n64_transform.hpp), `Pose` | Split at 20 matrices per draw. Keep pose data alive until the worker finishes |
| Projection matrix, `gSPPerspNormalize`, clip ratio | `clipDepth`, `camera`, `flat`, native frustum checks | Set the camera and projection. Port any nonstandard clip volume explicitly |
| `gSPViewport`, `gDPSetScissor` | [Screen::viewport and Screen::scissor](../../include/citrogx/n64_rect.hpp) | Map logical bounds to the selected LCD and set the clip |
| `gSPSetGeometryMode`, `gSPClearGeometryMode` | Material flags, cull mode and `N64State::mirrored`. `G_TEXTURE_GEN_LINEAR` uses the same mapping as `G_TEXTURE_GEN` | Set the mirror flag for instances that reverse winding |
| `gSPNumLights`, `gSPLight`, `gSPSetLights1` | Ambient plus one directional light, latched at vertex load | Set per-draw lights when a model has no fixed light |
| `gSPFogFactor`, `gSPFogPosition`, `gDPSetFogColor` | Projected depth, signed scale/start and fog color | Reserve one of the six stages for the mix |
| `gDPSetOtherMode`, cycle, render mode, alpha compare, blend color | [RasterPolicy::Explicit](raster.hpp), `N64Pixel` | Supply inherited mode fields and threshold. Use `Layer` for applications with their own pass state |
| `gDPSetDepthSource`, `gDPSetPrimDepth` | Rectangle depth metadata and [depth-only pixel state](../../include/citrogx/n64_rect.hpp) | Convert fixed depth to the selected projection. Meshes with a primitive depth source need a separate producer |
| `gDPSetCombineMode`, `gDPSetCombineLERP`, primitive and environment colors | [Combiner compiler](materials.cpp), [stage encoder](../../include/citrogx/n64_combiner.hpp) | Choose per-draw or fixed constants, including independent RGB and alpha |
| `gSPGrayscale`, grayscale color, two-color tint | [SpriteColor::LumaVertex, Interpolate, TintAndAdd and inverseTintCombiner](../../include/citrogx/n64_surface.hpp) | Supply vertex tint and primitive/environment colors |
| `gDPLoadTextureBlock`, `gDPLoadMultiBlock`, the `S` forms, tile loads, 4-bit forms | [Image and sampler conversion](textures.cpp) | Resolve resource bytes, tile origin and scale before submission |
| `gDPLoadTLUT_pal16`, `gDPLoadTLUT_pal256`, texture LUT | CI4 or CI8 palette selection and expansion | Supply every referenced entry. Missing entries fail the import |
| `gSPTexture`, filter, animated tile size | Stored UV transform, `N64_POINTS`, `scrollBy`, `N64State::scroll` | Set changing offsets without editing the source list |
| `gSPTextureRectangle`, flip, wide and image rectangles | [rect::texture](../../include/citrogx/n64_rect.hpp) with signed derivatives | Use a texture-only material for copy. Choose the widescreen anchors |
| `gDPFillRectangle`, wide fill, fill color | `rect::fill`, `rect::depth`, `clearColor` | Decode the target color, apply the logical rectangle or clear the full target |
| `gDPSetColorImage`, `gDPSetDepthImage` | Screen selection and color/depth buffers owned by CitroGX | Identify depth clears and choose an LCD. Arbitrary N64 memory targets need a port-specific producer |
| `gDPCopyFB`, `gDPReadFB`, `gDPSetTextureImageFB` | `copyPicture(Copy::Soft, …)`, `N64_PICTURE`, `pictureS`, `pictureT`, capture API | Mark the copied region and select a cell of the image |
| `gSPInvalidateTexCache` | Publish CPU writes and respect `lastUse` / `drawn` | Keep GPU storage immutable until completion. Rebind changed images |
| Pipeline mode, sync, `gDPFullSync` | Ordered draws, `endStep`, `finish` | Wait only at readback, release or synchronization boundaries |
| Dither, blend mask, combine key, texture detail, conversion and perspective defaults | Native fixed raster or authored material | No exact general N64 dither, chroma key, LOD or conversion emulation is implied |
| Collision-only lists | [CollisionGeometry](geometry.hpp) and `Converter::geometry` | Choose the surface, section, clip, winding, filtering and physics data format |

## 3. Boundaries and regression checks

- `fast3d` checks all three dialects, inherited state, CI4 and failure on unknown commands.
- `n64_commands` checks expanded resources, the packed diagonal, caller slots, matrix indices, texture selector roles, partial palette uploads, depth, fog and rectangles.
- `n64_geometry` checks traversal order, repeated roots, flags, winding and independent surface metadata.
- `n64_rect` checks signed texture coordinates, copy endpoints, flipped axes, depth clears and shared scissor boundaries.
- `n64_surface` checks all 17 color presets, the three-stage tint and the five raster choices in both screen and world space.
- `n64_paths` compares the eight vertex programs, the native mip pair and a draw into a layer.
- `n64_pack` writes a pack with its own tables, opens it, draws it and rejects damaged copies.

A command ID can encode many combinations. The inventory verifies which families the port uses. It does not certify every state combination or bit-exact rendering. A true second sampled image, non-affine model matrix, YUV, multi-light scene or signed intermediate that cannot survive PICA clamping needs a different authored draw. Unsupported operations produce a diagnostic or import error. The converter cannot write a pack while it has warnings.
