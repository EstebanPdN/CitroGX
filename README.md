<p align="center">
  <img src="docs/brand/header.svg" width="100%" alt="CitroGX Engine 1.0 for Nintendo 3DS">
</p>

# CitroGX Engine 1.0

CitroGX is a C++20 graphics library for Nintendo 3DS. It records draws and builds native PICA200 command lists.

Use it to replace the graphics code in a GameCube or Wii source port. Keep the simulation and draw order in your application. Prepare meshes, images and materials on the host. At run time, supply the camera, poses and surfaces.

CitroGX does not decode GX commands, run a disc image or convert a game. The examples generate all their data.

**[Developer manual (PDF)](https://github.com/EstebanPdN/CitroGX/releases/download/v1.0/CitroGX-Engine-1.0.pdf)** · [Read online](docs/manual.md) · [Download examples](https://github.com/EstebanPdN/CitroGX/releases/tag/v1.0) · [Changes](CHANGELOG.md)

## Run the examples

Open either `.3dsx` file in Azahar. Press **A** to pause or resume. Press **START** to exit.

| [Triangle](examples/triangle/main.cpp) | [Cube](examples/cube/main.cpp) |
| :---: | :---: |
| <img src="docs/triangle.png" width="280" alt="A triangle with interpolated vertex colors"> | <img src="docs/cube.png" width="280" alt="A rotating cube with a checker texture"> |
| Vertex colors and a flat projection | Perspective, depth, texture and pose interpolation |

Both captures come from Azahar. Version 1.0 targets New Nintendo 3DS. The standalone examples have no physical console test results yet.

## Build from source

Install [devkitPro](https://devkitpro.org/wiki/Getting_Started) with the 3DS development tools. Check that `DEVKITPRO` points to the installation. Use CMake 3.21 or later, Ninja and Python 3.9 or later.

```sh
git clone --branch v1.0 https://github.com/EstebanPdN/CitroGX.git
cd CitroGX
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake"
cmake --build build
```

The build creates `build/libcitrogx.a`, `build/triangle.3dsx` and `build/cube.3dsx`. It assembles and checks the vertex programs before it compiles the library.

## Add CitroGX to a port

Put the source in `external/CitroGX`. Enable C and C++ in the parent project. Replace `port` with the name of your existing target.

```cmake
add_subdirectory(external/CitroGX)
target_link_libraries(port PRIVATE CitroGX::CitroGX)
```

Start with [one draw](examples/triangle/main.cpp). Then replace one source material. Compare the same pose and camera before you change another draw.

| Task | Interface |
| --- | --- |
| Record a step, set a camera or submit a mesh | [render.hpp](include/citrogx/render.hpp) |
| Define texture operations, blending and depth | [hand.hpp](include/citrogx/hand.hpp) |
| Write a model or image converter | [native_format.h](include/citrogx/native_format.h) |
| Set color parameters | [parameters.hpp](include/citrogx/parameters.hpp) |
| Measure presentation and select a rate | [cadence.hpp](include/citrogx/cadence.hpp) |
| Apply a stencil mask or draw mist | [zone.hpp](include/citrogx/zone.hpp) and [mist.hpp](include/citrogx/mist.hpp) |
| Retain command lists for diagnosis | [audit.hpp](include/citrogx/audit.hpp) |

## Limits

- One top-screen view at 400 by 240 pixels. The application controls the lower screen.
- Three 2D texture units and six combiner stages per pass. Each group can use 20 matrices.
- Three step records and four command buffers use 7 MiB of linear memory. Other allocations require more space.
- One recording thread. Keep referenced data valid until the GPU finishes the step.
- Supply validated native records. The renderer trusts model offsets and index ranges.

## Development

Read the [contribution guide](CONTRIBUTING.md) before you bring a change from a port. Run the host tests and build both examples.

[MIT license](LICENSE) · [Origin and dependencies](THIRD_PARTY.md)
