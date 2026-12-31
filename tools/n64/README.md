# Convert Fast3D meshes for the PICA200

The converter runs on the build computer. A port supplies the addresses, vertex data, images and lights through [Source](fast3d.hpp). The 3DS needs the resulting meshes and GPU state. It never calls the converter.

## Build the example

Use a C++20 compiler on the computer and the devkitPro toolchain for the 3DS. Run these commands at the repository root.

```sh
cmake -S . -B build-host -G Ninja -DCITROGX_HOST_TESTS=ON
cmake --build build-host --target fast3d
build-host/fast3d build-host/shapes.bin build-host/shapes.inc
cmake -S . -B build-3ds -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
  -DCITROGX_N64_FIXTURE="$PWD/build-host"
cmake --build build-3ds --target n64_3dsx
```

Open `build-3ds/n64.3dsx`. The left triangle is red. The right triangle has a red corner, a green corner and a blue corner. Press START to exit. Both models come from the same commands. The right model inherits smooth shading from a preceding list. See the [source data](../../tests/fast3d.cpp) and [3DS program](../../examples/n64/main.cpp). They use only generated shapes.

## Supply the data

1. Implement `Source` for your files. Resolve segmented addresses on the computer. Keep texture bytes in cartridge order and give the converter host values for commands and vertices. Reject reads outside each resource.
2. Select `Microcode::Fast3D`, `F3DEX` or `F3DEX2`. Call `Converter::list` for each static root. Include the geometry flags of the caller and, when necessary, the address of the preceding list. Leave `anyOrder` false unless depth and blending permit regrouping.
3. Call `report`. Treat warnings as a failed import until the port handles the reported operation. For example, split a list at a matrix change and provide each transform in a pose. Use `material` for a state used with dynamic vertices.
4. Call `write` to make a binary pack and C tables. Pass a name and model number for each exported list. Compile the tables once. Keep the pack with the tables from the same conversion.

| Source operation | Converted data or draw |
| --- | --- |
| Load vertices, call or branch to a list, emit triangles | Indexed parts with 16-byte vertices and a bounding box |
| Geometry, shading and culling | Vertex colors or normals, a light, culling and reflection flags |
| Image, tile, block and RGBA5551 palette bank loads | Tiled images, wrap modes and texture coordinate transforms |
| One or two combiner cycles | Up to six texture environment stages and constant bindings |
| Alpha, depth, decal and blend state | A pixel mode or a port-supplied pixel state |
| Primitive, environment and fog colors | Material constants or values from the draw state |

This covers a subset of each microcode. One directional light, one sampled texture per material and six stages are available. Matrix stacks, arbitrary RDP operations, YUV and partial palette bank uploads need preparation by the port. The edge test, linear filtering and decal bias approximate original hardware behavior. Check each game against reference pictures.

## Draw on the console

Initialize GSP before `citrogx::n64::start`. Put the pack in 128-byte aligned linear memory. Check the actual file length against the header before opening it, and flush CPU writes. Use `open(bank, pack, tables)` for the generated tables or `open(bank, pack)` for a pack with embedded records. Use only trusted, validated inputs. The loader checks layout and table ranges, but does not inspect every index or GPU command.

Set the camera, viewport and scissor inside a step. Give `n64::draw` a pose and a state. The recorder copies the state. Keep borrowed meshes, poses, materials and images alive through the GPU work. A list with `N64_LOOSE` needs vertices from the port. Obtain its indices with `indices` and use the dynamic draw overload.

For dynamic effects, set scroll offsets in the state. For a screen inside the scene, select cells from a soft picture copy with `N64_PICTURE`. Use `lowerScreen` and `upperScreen` for the second LCD. Call `keepUpper` for a step that only updates the lower screen.

Use `numbers` to check the peak memory, repeated refreshes and lost draws. Two pictures per step allow the worker to interpolate transforms at a 30 Hz game rate. The actual display rate depends on the work per frame. Finish pending work before closing a bank or releasing the pack. Stop the engine before closing GSP.
