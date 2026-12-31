# Nintendo DS source ports

Use this guide to decide what to build on a computer, what must change on ARM11 each frame and what the PICA200 can draw directly. Each row links to the implementation. The scope is the subset used by the reference port. A title with different commands needs an explicit mapping and a test.

## Link one video device

With the devkitPro 3DS toolchain, add the engine and link its C++17 DS component. A project that already links `CitroGX::CitroGX` inherits this target.

```cmake
add_subdirectory(external/CitroGX)
target_link_libraries(port PRIVATE CitroGX::DS)
```

The component uses libctru and the math library. It owns the command buffer and GSP queue. Only one renderer may own them at a time. Initialize graphics first. Use one render thread for all [video calls](../include/citrogx/ds/video.hpp). Keep archive layouts, asset identifiers, game states and shader interfaces in the port.

## Build the inputs on a computer

These Python modules use the standard library. Keep them in the build and asset pipeline. Send the resulting arrays and compiled functions to the console. Reject unsupported input during conversion. Passing an unknown list through to a runtime decoder would defeat this design.

| Input | Module and entry | Output and limits |
| --- | --- | --- |
| Packed model display list | [ds_geometry](../tools/ds_geometry.py) · `compile_geometry` | Indexed triangles, fixed coordinates, matrix slots, normals, UVs and color roles. Preserve the returned state between related parts. |
| DS texture and palette | [ds_textures](../tools/ds_textures.py) · `decode_texture` | Linear RGBA8. Handle A3I5, indexed 4, 16 and 256 colors, compressed 4×4, A5I3 and direct RGB5A1. Format 5 needs block descriptors. Missing palette words are errors unless padding is explicitly enabled. |
| Linked PICA code and operand descriptors | [ds_program](../tools/ds_program.py) · `vertex_upload` | Register bursts with lengths and padding, ready for a native command list. Assemble valid PICA programs first. The port binds entry points and uniforms. |
| Sequence data and entry offsets | [ds_sequence](../tools/ds_sequence.py) · `analyze` | Reachable instructions and blocks for a native code generator. Follow branches, conditional skips, track starts, calls, returns and loops with a state budget. The port emits the functions and supplies variable operands. |
| Message offsets, dialogue controls and timed events | [ds_controls](../tools/ds_controls.py) · `dialogue_lines`, `timeline` | Validated line boundaries and cues. The port supplies control classification, headers, mutable fields and handlers. Emit native calls at build time. |

### Geometry commands accepted by the converter

| Packed byte | Meaning | Native representation |
| --- | --- | --- |
| `00` | Padding | No output |
| `14` | MTX_RESTORE | Matrix slot on a vertex |
| `20`, `21`, `22` | COLOR, NORMAL, TEXCOORD | BGR555, signed 1.9 normal, signed 12.4 UV |
| `23`, `24` | VTX_16, VTX_10 | Absolute position in 4.12 |
| `25`, `26`, `27` | VTX_XY, VTX_XZ, VTX_YZ | Replace two components, keep the third |
| `28` | VTX_DIFF | Accumulate a signed delta |
| `30` | DIF_AMB | Diffuse and vertex color state for the material |
| `40`, `41` | BEGIN_VTXS, END_VTXS | Triangles, quads, triangle strips and quad strips become index triples with the appropriate winding |

For instance, a quad should leave the converter as two triangles. The ARM11 can reuse the index buffer on every frame. [Synthetic geometry cases](../tests/ds_geometry.py) show how to pack inputs and check winding, offsets and failures. Model commands outside this table require a new implementation.

## Prepare dynamic data on ARM11

Use the C arithmetic header or the C++ functions in `citrogx::ds`. Preserve units when moving data between modules.

| DS operation or state | Native equivalent | Checks |
| --- | --- | --- |
| Divider, square root and 20.12 arithmetic | [arithmetic.h](../include/citrogx/ds/arithmetic.h) uses an estimate with integer checks and defined low-word wrap. Respect the input range of each helper. | [Arithmetic](../tests/ds_arithmetic.hpp) |
| POLYGON_ATTR and TEXIMAGE_PARAM | [geometry.hpp](../include/citrogx/ds/geometry.hpp) exposes the kept faces, mode, ID, light mask, depth policy, alpha, size, coordinate mode and addressing. A wireframe has an alpha field of zero, but its edges are opaque and write depth. Mirror applies only to a repeating axis. | [Geometry](../tests/ds_geometry.hpp) |
| Projection, viewport, UVs and shadows | [geometry.hpp](../include/citrogx/ds/geometry.hpp) rotates a Q12 projection, maps depth to the PICA clip volume and builds UV rows. Reserve stencil bit 0 for a shadow volume and bit 7 for its owner. | [Geometry](../tests/ds_geometry.hpp) |
| Four lights, toon color and specular response | [lighting.hpp](../include/citrogx/ds/lighting.hpp) transforms signed directions, prepares light rows, expands RGB5 and packs 128 shininess entries. Update only changed rows. | [Lighting](../tests/ds_lighting.hpp) |
| Lighting shared by repeated normals | [vertex.hpp](../include/citrogx/ds/vertex.hpp) prepares material products once on ARM11, applies signed dot products, optional shininess, toon or grayscale and emits an RGBA8 vertex color. | [Vertex colors](../tests/ds_lighting.hpp) |
| Cull, depth, alpha, stencil and blending | [effects.hpp](../include/citrogx/ds/effects.hpp) writes a bounded batch of changed registers before a draw. Check `Deltas::valid()` before submission. Discard an overflowing batch and rebind the complete state. | [Effect packets](../tests/ds_submission.hpp) |
| BG, OBJ, priorities and blending | [layers.hpp](../include/citrogx/ds/layers.hpp) computes screen block offsets, palette indices, sprite bounds with the wrap at line 256 and tile addresses, affine coordinates, occlusion and blend weights. A separate overlay may require another pass. | [Layers](../tests/ds_layers.hpp) |
| Mutable 4-bit and 8-bit text backgrounds | [text.hpp](../include/citrogx/ds/text.hpp) reads a latched 32-column tile map with current character data. It groups adjacent solid tiles and emits runs of equal color. Use palette banks at 4 bits, a shared 256-color palette at 8 bits, flips, transparent index zero and horizontal wrap. Extended palettes and mosaic require a separate path. Clip to 256 × 192 before scaling. Publish only complete batches. | [Text planes](../tests/ds_layers.hpp) |
| Brightness and fog | [ds.hpp](../include/citrogx/ds.hpp) prepares intensity constants and fits the 32 DS fog samples to 128 PICA intervals. The W-buffer fit approximates color fog. Alpha-only fog requires another path. | [Ramp and intensity](../tests/contracts.cpp) |
| Dirty image rows | [transfer.hpp](../include/citrogx/ds/transfer.hpp) lays out ARGB rows as 8×8 RGBA tiles with vertical inversion at 1× or 2×. Keep source and destination separate. | [Transfers](../tests/ds_layers.hpp) |
| PCM playback and capture | [mixer.hpp](../include/citrogx/ds/mixer.hpp) advances signed sample positions with fixed or varying ticks, looping and stereo gains. The ARM11 path uses DSP instructions. The portable C++ path serves as a reference. | [Mixer](../tests/ds_mixer.hpp) |

## Submit native PICA200 commands

1. Allocate a 16-byte aligned command arena with [video::start](../src/ds/video.cpp). Create LCD targets or use a texture as an offscreen surface. Call `begin` before reusing the previous frame's resources.
2. Clear the target or a band of complete eight-row tiles with `clearRows`. Split the current list before a fill that must follow a draw. Use [raster::target](../include/citrogx/ds/raster.hpp) with physical byte addresses and physical dimensions. A rotated top screen uses 240 × 400. A bottom screen uses 240 × 320.
3. Emit the prebuilt shader upload. Select a vertex layout, sampler, scissor and optional fog table. Scissor ends are exclusive at the API and inclusive on the device. [Uniforms](../include/citrogx/ds/uniforms.hpp) emits contiguous dirty ranges across 96 float, four integer and 16 Boolean slots.
4. Use [packets](../include/citrogx/packets.hpp) and [Words](../include/citrogx/commands.hpp) for materials, texture stages and draws. Check capacity and return values before publishing the cursor. Keep all referenced buffers live until the transfer finishes.
5. Link each LCD with `output`, mark drawn targets as used and call `end`. The completion callback swaps the screens after the transfers. For overlapping work, `beginRecord` and `endRecord` use a separate caller-owned buffer and queue. The caller must schedule replay and fence it.
   `syncTransfer` rejects an output below 64 × 64 pixels, because such a transfer can stop a console.
6. Drain pending work, destroy surfaces before their borrowed textures, release textures and call `fini` before shutting down graphics.

[Submission checks](../tests/ds_submission.hpp) cover small buffers, invalid extents, packed register fields, sparse uniforms and a live 3DS queue. See the [command list chapter](book/03-command-lists.md) for register examples.

## Add another equivalence

Supply a small generated input, specify the expected result and the failure case, then add the mapping and its test together. Compare the port's generated data, inspect the linked executable and run the relevant scenes on both screens. A passing contract establishes the behavior of its inputs. Pixel equivalence and timing require separate measurements against synchronized reference frames and the target model.
