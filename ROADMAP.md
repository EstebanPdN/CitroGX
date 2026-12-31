# CitroGX 1.1 roadmap

Bring the native port modules into one source tree and one build. Keep the engine usable by
a new application with no game assets, script engine or converter. The [1.0 release](https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0)
remains the stable download until a separate release is approved.

## Source map and acceptance criteria

Each row links to the original discussion. A merge must keep the code, examples, conversion
tools, test vectors, attribution and limits of that proposal. Use generated inputs in this tree.

| PR | Port experience | Acceptance test |
|---|---|---|
| [#1](https://github.com/EstebanPdN/CitroGX/pull/1) | Wind Waker, painted meshes, shadow transitions, tall ETC1 chains | Check weighted normals, coverage, alpha and opt-in mip limits. Exercise the cube preview. |
| [#2](https://github.com/EstebanPdN/CitroGX/pull/2) | Worms 3D, paired LCDs | Keep top-only clients working. Switch targets twice, preserve independent depth and camera history, check radar input and capture. |
| [#4](https://github.com/EstebanPdN/CitroGX/pull/4) | The Minish Cap, Canvas and GBA | Compile the flow fixture, run C11 and ARM tests, compare indexed output and independent LCD transfers. |
| [#5](https://github.com/EstebanPdN/CitroGX/pull/5) | A Link to the Past, SNES raster and audio | Exercise rows, objects, RGB5 arithmetic, audio, fixed overlays and plane priorities. |
| [#6](https://github.com/EstebanPdN/CitroGX/pull/6) | SM64DS, DS packets and conversion | Use one bounded writer. Check full packets, rejected writes, DS arithmetic, audio, fog, lighting, layers and offline tools. |
| [#7](https://github.com/EstebanPdN/CitroGX/pull/7) | Starwing, ordered quads and SNES C++ | Keep both SNES APIs. Check order, stereo, edges, palette, masks, pixel centers and the night train. |
| [#8](https://github.com/EstebanPdN/CitroGX/pull/8) | Mario Kart 64 and Super Mario 64, Fast3D | Generate the pack on the host. Verify the ARM link excludes the converter. Exercise lower-only updates and dynamic vertices. |
| [#9](https://github.com/EstebanPdN/CitroGX/pull/9) | Worms 3D, GX and Lua 5.0 | Integrate after #6. Verify all inventoried calls, alpha and texture paths, closures, iterators and callback continuations. |
| [#10](https://github.com/EstebanPdN/CitroGX/pull/10) | Legend of Doom, GZDoom adapter and UI | Verify ZScript, DECORATE and ACS fixtures, reject mismatches, preserve map layers, offscreen submission and the short queue. |

## Integration sequence

1. Record the head of every open request and include each commit in the integration history.
   Audit local ports for dependencies on private headers, command layout and build flags.
2. Share the command writer, then add the data producers. Keep C, C++ and generated code
   usable at their existing language levels. Keep host-only tools out of ARM binaries.
3. Reconcile the device, worker, painter and software GPU together. Give each queue a
   single owner. Distinguish a paired LCD update, a retained upper picture and an offscreen
   pass. Test synchronization as well as pixels. Keep the existing serialized formats.
4. Build every test and example together. Use distinct target names for colliding demos.
   Check the normal and reduced queue, a consumer build and an isolated clean build.
5. Audit the emitted ARM11 instructions and PICA200 vertex programs. Ship optimized paths
   only with a reference implementation, identical results and reproducible evidence.
6. Run the complete host suite and the 3DS programs in embedded Azahar. Record tests by
   environment. Compare source tips again, publish the combined pull request and verify its
   checks before retiring superseded requests. Keep the branches for pinned consumers.

## Performance decisions

| Work | Candidate | Evidence needed |
|---|---|---|
| Common renderer and GX | Matrix rows, uniform packing, indexed packets and dirty state | Identical command streams, including capacity failures. Compare ARM code size, loads, stores and time per packet. |
| SNES, GBA and DS | Palette expansion, tile conversion, packed samples and fixed-point math | Compare every 15-bit color, both alpha choices, signed extremes, odd tails and legal alignments. Verify overflow and rounding rules. |
| N64 and scene shaders | Matrix palette loads, projection, lighting and texture coordinates | Assemble every program, compare output on fixtures and count instructions on the affected paths. Verify the register budget. |
| Doom and Lua | Generated control flow, continuations, binding and layout | Compare returns, side effects, pauses and rejection paths with a reference. Keep script and game data in the consumer. |

Use the same compiler and flags for both variants. Time repeated batches with changing inputs
and a checked result. Report the median, spread and target. Compiler output alone can prove
fewer instructions, but cannot predict frame rate. Keep portable code for host tests and any
case without a repeatable gain. Measure CPU work separately from GPU and VBlank waits.

## Release gates

- Run host contracts, converter rejection tests, shader checks, software pictures and documentation checks.
- Build all 3DSX programs, including optional checks and the generated Fast3D fixture. Verify the examples in Azahar.
- Rebuild clients that use changed structures. Check a fresh checkout and the CI job on the exact pull request head.
- Before tagging, verify Old and New 3DS timing, memory pressure, both LCDs, stereo, HOME,
  lid suspension, restart and audio continuity on hardware. Report untested cases separately.
- Regenerate the manual and asset checksums from the approved revision, then verify the
  published downloads. A pull request alone does not publish a release.

## Integrated changes by subsystem

| Workstream | Implementation in 1.1 | How to review |
|---|---|---|
| Public API and assets | Recompile changed surfaces, keep the existing versioned file formats and distinguish the alternate renderer's layout. | [Migration](docs/techniques.md) |
| Queue, memory and displays | Reject a second owner, preserve independent camera history, retain the upper LCD, finish a hidden transfer before record reuse and support the short queue. | [Handoff](tests/ownership.cpp) and [LCDs](tests/dual.cpp) |
| Shadows | Keep stencil and projected marks, weighted maps, six or eight atlas slots, static and dynamic sunlight, close maps and optional indoor filtering. | [Coverage](docs/shadows.md) and [sun maps](hd/src/sunlight.cpp) |
| Lighting | Preserve unlit and vertex colors. Offer painted normals, room light, direction, rim, edge, lamp, glow and ambient terms. | [Selection](hd/include/citrogx/hd.hpp) and [lamp windows](hd/src/lamp_window.hpp) |
| Geometry and visibility | Clip receivers, group opaque draws by map, reject hidden geometry and optionally test skinned groups. Close open edges between meshes and keep ribbons at least one pixel wide. | [Visibility](hd/src/veil.cpp), [coverage checks](tests/hd), [seams](include/citrogx/seams.hpp) and [thin bands](include/citrogx/thin_band.hpp) |
| Textures and effects | Guard tall ETC1 images, retain layer and plane updates, import paired RGBA16 levels and keep existing water, fog, depth and bloom paths. | [Picture tests](tests/pictures.cpp) and [N64 comparison](tests/n64_paths.cpp) |
| Transfer limit | Keep each output of the display transfer unit at 64 × 64 pixels or more. Tile smaller plane rows and Canvas uploads on ARM11, and report a smaller transfer in the software GPU. | [Rule](include/citrogx/detail/transfer.hpp) and [picture tests](tests/pictures.cpp) |
| Time and stability | Compare two poses, reject invalid motion, keep queue pressure and input timing separate, cap suspend waits and join workers on stop. Start an HD session again without state from the last one. | [HD session](hd/src/render.cpp) and [device check](tests/hd_device.cpp) |
| SNES and GBA | Use packed raster, ordered quads or indexed Canvas with the port's own ordering, tile and palette policy. | [C operations](docs/snes.md), [C++ operations](docs/book/snes.md) and [GBA](docs/gba.md) |
| DS and N64 | Cover changing 4-bit and 8-bit text, packet reuse, model import, dynamic vertices and the original and specialized shader paths. Write packs with lookup tables, and draw N64 models in layers and on either screen. | [DS guide](docs/ds.md) and [Fast3D](tools/n64/README.md) |
| GX, Lua and Doom | Preserve the operation inventories and validate generated control flow, typed returns and resume points. | [GX](docs/gx.md), [Lua](docs/lua50-aot.md) and [Doom](docs/doom/README.md) |
| ARM11 and PICA200 | Retain measured packed paths, the scalar reference, a smaller shader upload and specialized paths for vertex-heavy scenes. | [Measurements and validation](docs/validation.md) |

## Remaining work before a public release

The integration pull request is the review point. Run the console checks above before
selecting new defaults for specific ports. Include the small uploads of the
[Canvas example](examples/canvas/main.cpp): an emulator accepts sizes that stop the transfer unit. A comparison in an emulator provides
functional evidence but cannot establish physical memory bandwidth or input latency.
Keep the 1.0 tag and downloads available to current users.
