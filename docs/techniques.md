# Choose a renderer for your port

Start with the picture the player needs. A car on level ground can use a projected mark.
A moving character in a room can use a silhouette. A sunlit landscape can benefit from
cached maps of the stationary scenery and a separate update for moving objects.

## Choose a queue owner

| If the port already has… | Use | Who prepares the picture |
|---|---|---|
| A list of scene objects, poses and materials | [CitroGX::CitroGX](../include/citrogx/render.hpp) | The main thread records a step and the worker builds native lists. |
| Painted models, rooms, sunlight and local lamps | [CitroGX::HD](../hd/include/citrogx/hd.hpp) | The alternate scene worker selects the compact or enhanced painter. |
| An indexed sprite or tile batch | [Canvas](../include/citrogx/canvas.h) | The calling thread submits indexed geometry, masks and LCD transfers. |
| Packed triangles with two color planes | [Raster](../include/citrogx/raster.h) | The application sets the draw order, priority and RGB5 arithmetic. |
| Its own stereo queue and ordered layers | [QuadList](book/quads.md) and [Words](../include/citrogx/commands.hpp) | The application owns submission, memory fences and presentation. |
| Two screens using the DS port modules | [CitroGX::DS](ds.md) | The DS queue handles display transfers and completion callbacks. |
| Converted Fast3D geometry | [N64](../tools/n64/README.md) | The scene worker uses a different vertex program. Import on the build computer. |

The scene, HD, DS, Canvas and Raster backends use the same GSP callbacks. A second
initialization fails while another one owns them. Finish work and call the matching
shutdown function before switching. DS needs all of its borrowed lists and targets back
before `fini()`. After a GPU stall keep its buffers intact and exit. External queues,
including queues that consume QuadList, must coordinate their own access.

Scene, N64 and HD can coexist in a build. Each startup selects one vertex program family.
A port can also stay in the same family and change materials or effects between steps.
For the game thread, choose one place to own initialization, recording and shutdown.

## Choose a display policy

| Policy | Calls | Important limit |
|---|---|---|
| Game on top, application UI below | `citrogx::start()` | The bottom LCD remains available to the application. |
| Synchronized game and touch view | `startDual()`, `selectScreen()`, `captureBottom()` | Use two BGR8 displays. Both targets clear each step. Set the camera after switching. |
| Update a retained lower image | `lowerScreen()`, `upperScreen()`, `keepUpper()` | A single RGB565 lower pass shares the main target. Use it with `start()` or `n64::start()`. |
| Prepare a texture or menu privately | `beginStep(1)`, record reads, `endOffscreenStep()` | Wait for the step to retire. Both LCDs keep their previous image. A retained lower pass is incompatible. |
| Discard an unfinished picture | `dropStep()` | Neither LCD changes. |

A paired bottom camera has its own history. A retained lower pass cannot perform a
readback, depth query or effect that borrows the upper target. Use `lowerPicture()`
after completion to inspect the RGB565 output. A private pass may use a pair of
128 × 128 layers and a 256 × 512 retained plane. The layers share `Copy::Soft` and the
plane uses `Copy::Sharp`. Assign these buffers to a single purpose during their lifetime.
The reduced N64 allocation has no Sharp plane.

## Select a shadow technique

| Technique | Good starting point | Memory and work |
|---|---|---|
| Unlit or painted geometry | UI, stylized sprites, distant scenery | No shadow target or extra receiver draws required. |
| Projected mark | A small object on a known floor | [Decal pieces](../hd/include/render/decal.hpp) use the depth and stencil tests. The port supplies floor geometry and can supply a height query. |
| Silhouettes | A few moving bodies | Draw outlines to an atlas, then sample the occupied cells. Start with [the island](../examples/scenes/island.cpp). |
| Weighted cascades | A port that owns its own light maps | [Coverage and splitting](shadows.md) and [normals](normals.md) run independently of the HD backend. Keep the same pose, triangles and alpha test on both passes. |
| Cached sunlight | Stationary scenery plus moving objects | The HD painter tracks four map levels, prepares replacement strips and updates moving regions. Extra maps are allocated on demand. |
| Sun and silhouettes | A moving subject that also needs a contact shadow | Reserve two of the eight silhouette slots for the close map. Use the same atlas assignment in the capture and receiver passes. |

For the core cascade helper, draw the coarse surface first. Copy the surface and call
`shadow::overlay(copy, weight)` for the fine pass. The helper selects equal depth,
disables depth writes and resets an inherited blend constant. It rejects blended and
stencil-sensitive surfaces. Omit an unnecessary pass at a weight endpoint.

A nonzero `Surface::blendColor` supplies the entire PICA constant in `0xAABBGGRR`
order. When it is zero the writer uses `blendAlpha` in the top byte. Set both fields
to zero for a transparent black constant. Color and mask alpha remain separate.

## Select the Wind Waker renderer

Enable the optional backend before adding the project. The top-level example build
enables it automatically. An embedded dependency leaves it off by default.

```cmake
set(CITROGX_HD ON CACHE BOOL "Use the alternate scene renderer")
add_subdirectory(external/CitroGX)
target_link_libraries(port PRIVATE CitroGX::HD)
```

The HD target retains the source port's `render` and `native` namespaces. The main
target uses `citrogx` and `citrogx::native`. Qualify the types when both headers are
present. Each renderer owns its own surfaces, poses, records and shader tables.
Recompile clients and use the matching converter. A common version number alone
does not make two memory layouts interchangeable.

```cpp
#include <citrogx/hd.hpp>

bool beginScene(const render::Hd& light, citrogx::hd::Plan& plan) {
    using namespace citrogx::hd;
    render::beginStep(1);
    if (!render::inStep()) return false;
    Techniques options{Shadows::SunAndSilhouettes, Lighting::DirectionalAndLamps,
                       Filtering::SoftIndoors};
    plan = choose(options, light);
    plan.apply();
    return true;
}
```

1. Initialize gfx. Call `render::start(render::Profile::Automatic)` and check its result.
   For a compact session even on New 3DS, request `render::Profile::Compact`. Stop the
   current session before changing profile.
2. Supply a normalized downward sun direction, a positive reach, the subject location
   and a scenery revision. Increase that revision when the set of stationary objects
   changes. Set the range and color of each lamp. The renderer caps lamps at eight and
   occluder lids at four. Give each moving object its current and previous pose.
3. Call the example function above. `plan.silhouettes` is the available budget. The port
   records outline geometry and chooses its receivers. A fallback gives the application
   an outline budget when the requested sun, light range or wide atlas is unavailable.
   A later failure to allocate the map cache disables that sun pass. The plan describes
   the requested work before the worker runs.
4. Record the camera and meshes. `render::lens()` returns the camera relative to the
   snapped origin, forward direction and pixel width at unit distance. Use `lookAround()`
   for scenery occlusion and `forgetScenery()` before releasing a room. Optional joint
   bounds can reject an entire skinned group. Measure that extra CPU cost in your scene.
5. Use `render::brighten()` before the interface when gain, glow or corner shading is
   enabled. Call `render::endStep()`. Check `numbers().lost`, `numbers().crooked`
   and the displayed frame costs. Use `prepareSuspend()` before GPU handoff.
6. Finish the last step and call `render::stop()`. Shutdown joins the map filtering
   worker before freeing its backing storage. The LCD retains the last displayed slot.

The compact profile uses two recording slots, smaller command lists and the compact
painter. It skips the extra hue tables and wide atlas. The automatic path on New 3DS
can use the enhanced painter with material lighting, a directional light or additional
lamps. The HD name refers to the lighting model. LCD resolution stays the same.

## Compare two choices

Keep the same camera, input, asset set, build flags and display policy. Compare the
pictures first. Then measure the worker, GPU and transfer separately. Record peak
times, repeated refreshes, lost draws and memory headroom. A faster CPU routine will
not shorten a frame that is waiting on the GPU.

- [Nightfall](../examples/lighting/main.cpp) checks compact, automatic and restart.
  Press A to toggle silhouettes and B to change glow on a capable session.
- [Sunlight](../tests/hd_device.cpp) reuses generated geometry, switches lamp tables,
  changes scenery and checks the result before and after restart.
- [Validation](validation.md) lists measurements, build switches, compatibility and open hardware work.
