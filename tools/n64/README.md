# Convert Fast3D meshes for the PICA200

The converter runs on the build computer. A port supplies the addresses, vertex data, images and lights through [Source](fast3d.hpp). The 3DS needs the resulting meshes and GPU state. It never calls the converter.

[Command-by-command equivalences](EQUIVALENCES.md) · [Host API](fast3d.hpp) · [Native API](../../include/citrogx/n64.hpp)

## Add the converter to a port

Use the host toolchain for the asset compiler. Add this directory to the build that owns the port's importer.

```cmake
add_subdirectory(path/to/CitroGX/tools/n64 fast3d-tools)
target_link_libraries(my_importer PRIVATE CitroGX::Fast3D)
```

In the separate 3DS build link the game to `CitroGX::CitroGX`. The converter target refuses the console toolchain. The sample CI checks the final ELF for the native draw functions and for accidental converter linkage.

## Build the example

Use a C++20 compiler on the computer and the devkitPro toolchain for the 3DS. Run these commands at the repository root.

```sh
cmake -S . -B build-host -G Ninja -DCITROGX_HOST_TESTS=ON
cmake --build build-host --target fast3d n64_geometry n64_rect n64_surface n64_commands
ctest --test-dir build-host -R "fast3d|n64_" --output-on-failure
build-host/fast3d build-host/shapes.bin build-host/shapes.inc
cmake -S . -B build-3ds -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
  -DCITROGX_N64_FIXTURE="$PWD/build-host"
cmake --build build-3ds --target n64_3dsx
```

Open `build-3ds/n64.3dsx`. The left triangle is red. The right triangle has a red corner, a green corner and a blue corner. The lower LCD shows three color bars and an interpolated quad. Press START to exit. Both models come from the same commands. The right model inherits smooth shading from a preceding list. See the [source data](../../tests/fast3d.cpp) and [3DS program](../../examples/n64/main.cpp). They use only generated shapes.

## Supply the data

1. Implement `Source` for your files. Resolve segmented addresses on the computer. Keep texture bytes in cartridge order and give the converter host values for commands and vertices. Reject reads outside each resource.
2. Select `Microcode::Fast3D`, `F3DEX` or `F3DEX2`. Call `Converter::list` for each static root. Include the geometry flags of the caller and, when necessary, the address of the preceding list. Leave `anyOrder` false unless depth and blending permit regrouping.
3. Call `report`. Resolve warnings before export. The writer returns false if any remain. Split a model if it uses more than 20 distinct affine transforms. Use `material` for a state used with dynamic vertices.
4. Call `write` to make a binary pack and C tables. Pass a name and model number for each exported list. Compile the tables once. Keep the pack with the tables from the same conversion. Each exported static model has a companion `NAME_matrices` array of 3 × 4 transforms. Supply these or their animated replacements in a pose.
5. If the game must not compile tables, call `writePack` instead. It writes one file with the materials, combiners and lists inside. A list gets the number of its place in the argument. `extra` holds bytes of your own, for example the poses and the names. This file does not include the `NAME_matrices` arrays.

```cpp
#include "fast3d.hpp"

bool exportShip(fast3d::Converter& build, fast3d::Address body, fast3d::Address wings) {
    const unsigned lists[]{build.list(body, {}), build.list(wings, {})}; // Numbers 0 and 1 in the pack.
    build.report(stderr);
    return build.writePack("ship.bin", {lists[0], lists[1]});
}
```

| Source operation | Converted data or draw |
| --- | --- |
| Load vertices, call or branch to a list, emit triangles | Indexed parts with 16-byte vertices and a bounding box |
| Geometry, shading and culling | Vertex colors or normals, a light, culling and reflection flags |
| Image, tile, block and RGBA5551 palette bank loads | Tiled images, wrap modes and texture coordinate transforms |
| One or two combiner cycles | Up to six texture environment stages and constant bindings |
| Alpha, depth, decal and blend state | A pixel mode or a port-supplied pixel state |
| Primitive, environment and fog colors | Material constants or values from the draw state |

This covers a subset of each microcode. One directional light, one sampled texture per material and six stages are available. The converter accepts model matrix pushes, multiplication, loads and pops. Supply the camera projection separately. Arbitrary RDP operations and YUV need preparation by the port. The edge test, linear filtering and decal bias approximate original hardware behavior. Check each game against reference pictures.

The state words decide more than the mode of a draw. The converter follows these rules of the RDP and the RSP:

- One-cycle mode uses the second half of the combiner word. It cannot read COMBINED.
- Flat shading gives the triangle the color of its first vertex. The Fast3D microcode names this vertex with the flag of the command. With light, the normal of the vertex counts.
- `gSPModifyVertex` changes S and T after the scale of the texture. The converter divides them by this scale.
- `gDPLoadBlock` with a line step of zero needs data whose odd rows already have exchanged halves. The converter puts them back in sequence.
- A tile that was loaded with 8-bit texels can hold a 4-bit image.
- Extra levels count only while texture LOD is on.
- A combiner that reads no texel needs no image, even if the texture is on.

## Select the output for each root

- For an ordinary model use `list`. The importer retains the vertex cache and state across calls, including the state of `ListOptions::before`. For a known caller vertex range, set `vertices`, `firstVertex`, `vertexCount` and `firstSlot`. They participate in the cache key.
- For an expanded resource, read its reference on the host and use [expanded](expanded.hpp) to normalize the operation. Supply the returned command from `Source::command`. Vertices with an offset use the source's vertex index. Light addresses and palette addresses must support byte offsets.
- Use `RasterPolicy::Layer` for layer-based passes or `RasterPolicy::Explicit` for the port's strict depth comparison, inclusive decals, explicit thresholds and independently selected blend and write masks.
- For rectangles, call `rectangles` and emit [native quads](../../include/citrogx/n64_rect.hpp) in order. The screen producer owns the selected image, target format, clip, color and pixel material. Keep screen operations separate from model roots.
- For static collision roots, pass a visitor to `geometry`. The following example collects positions, flags and surface metadata. A port can apply its own physics filters and serialize the indexed data. The pass does not sample textures.

```cpp
#include "geometry.hpp"

fast3d::CollisionGeometry collect(const fast3d::Source& source, fast3d::Address root, bool mirror) {
    fast3d::Converter build(source, fast3d::Microcode::F3DEX);
    fast3d::CollisionGeometry mesh;
    mesh.surface = {1, 3, 0};
    mesh.reverseWinding = mirror;
    build.geometry(root, {}, std::ref(mesh));
    if (build.warnings()) throw std::runtime_error("Incomplete collision geometry");
    return mesh;
}
```

## Draw on the console

Initialize GSP before `citrogx::n64::start`. Put the pack in 128-byte aligned linear memory. Check the actual file length against the header before opening it, and flush CPU writes. Use `open(bank, pack, tables)` for the generated tables or `open(bank, pack)` for a pack with embedded records. Use only trusted, validated inputs. The loader checks layout and table ranges, but does not inspect every index or GPU command.

Set the camera, viewport and scissor inside a step. Give `n64::draw` a pose and a state. The recorder copies the state. You can also draw into a 128 × 128 layer after `beginLayer()`. A layer has no depth buffer, so sort the parts, and it keeps the alpha of each draw. Keep borrowed meshes, poses, materials and images alive through the GPU work. A list with `N64_LOOSE` needs vertices from the port. Obtain its indices with `indices` and use the dynamic draw overload.

For dynamic effects, set scroll offsets in the state. For a screen inside the scene, select cells from a soft picture copy with `N64_PICTURE`. Use `lowerScreen` and `upperScreen` for the second LCD. Call `keepUpper` for a step that only updates the lower screen.

Use `numbers` to check the peak memory, repeated refreshes and lost draws. Two pictures per step allow the worker to interpolate transforms at a 30 Hz game rate. The actual display rate depends on the work per frame. Finish pending work before closing a bank or releasing the pack. Stop the engine before closing GSP.

## Authored trilinear pairs

The converter recognizes two-cycle interpolation by the LOD fraction with two RGBA16
tiles that have matching coordinates and distinct texture memory addresses. Supply a
linear filter and equal power-of-two dimensions of at least 16 texels per axis. The
first tile stays intact. A 2 × 2 box filter reduces the second authored tile to the
size of the next PICA mip level. The PICA sampler chooses the blend from its own
derivatives. This approximates the source LOD rule. Other active LOD modes produce
a warning and block export.

Use `n64::startSpecialized()` to upload a separate path for each of the eight combinations
of lighting, reflection and fog. Use `n64::start()` for the smaller upload. Both accept
the same version 2 packs. Older tools compiled only `fast3d.cpp`. They must now link
`CitroGX::Fast3D`, or compile `fast3d.cpp`, `materials.cpp`, `textures.cpp` and `pack.cpp` together.
