# CitroGX Engine 1.0

Developer manual for Nintendo 3DS. All code uses C++20 unless a block specifies another language.
Use the [complete examples](../examples) for startup, input and error handling.

## 01 / Scope / What CitroGX does

CitroGX records draw calls on the CPU. A worker builds command lists for the PICA200. The GPU draws the top screen.

### Decide what to port

Keep the game simulation, animation rules and draw order in your application. Replace each graphics operation with a call that describes its result. For example, submit a mesh and its pose instead of replaying a display list.

| Owner | Responsibility |
| --- | --- |
| Host tools | Read source formats. Convert geometry, textures and material rules. |
| Application | Select the camera, update poses and supply the draw order. |
| CitroGX | Store draw records, build commands and manage GPU work. |
| PICA200 | Transform vertices, sample textures, combine colors and test pixels. |

### Light and shadow helpers

[Prepare normals and directional light](normals.md) for painted or jointed meshes.
[Keep directional shadows stable](shadows.md) covers caster bounds, two-pass blending and the optional ETC1 mip guard. Hold B in the cube example to check a blend with generated textures.

### Check the boundary

The library has no GX command decoder. It does not load a GameCube or Wii executable. Supply code that runs on ARM and data that the renderer can use. No disc, game SDK or game assets are necessary for the examples.

### Where the design came from

The Twilight Princess port moved static graphics work to the host. The Wind Waker port used a draw interface for native commands. This release extracts the renderer variant from the Skyward Sword port. Its separate GX compatibility code stays outside this library.

[Source](../include/citrogx/render.hpp)

## 02 / Setup / Build both examples

Use a shell with Git, CMake 3.21 or later, Ninja and Python 3.9 or later. Install devkitPro with devkitARM, libctru, picasso and 3dsxtool.

### Configure the build

Set `DEVKITPRO` to the installation directory. Use the toolchain file from that directory. Run these commands in a new directory.

```sh
git clone --branch v1.0 https://github.com/EstebanPdN/CitroGX.git
cd CitroGX
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake"
cmake --build build
```

### Check the output

| File in build/ | Use |
| --- | --- |
| libcitrogx.a | Link the renderer into your program. |
| triangle.3dsx | Check the top screen and vertex colors. |
| cube.3dsx | Check depth, texture sampling and motion. |
| shaders/programs.shbin | Inspect the assembled programs if validation fails. |

### Correct a configuration error

If CMake selects a host compiler, use a new build directory. Check the toolchain path before you configure it. If picasso is missing, install the 3DS tools. Do not copy a shader binary from another build.

[Source](../CMakeLists.txt)

## 03 / Tutorial / Draw a triangle

Run `triangle.3dsx`. The top screen shows a triangle. Each corner has a different color. The GPU interpolates the colors across the face.

![Triangle in Azahar](triangle.png)

### Select the material

Use a stage that keeps the vertex color for RGB and alpha. The surface uses opaque pixels. The depth comparison always passes.

Use three PlainVertex records. Each record has three position floats and four color bytes. The array occupies 48 bytes before alignment. The example uses the identity projection and Z = -0.5. The code below defines the aliases for this manual.

```cpp
namespace gx = citrogx;
namespace h = gx::hand;
constexpr auto color = h::keep(h::Raster);
constexpr auto look = h::look({{color, color}});
constexpr auto surface = h::surface(
    look, h::pixels(h::Opaque, h::NoDepth));
```

### Change one input

Press A to pause. Press A again to resume. Press START to exit. In `draw()`, change the red component of vertex 0. Rebuild the example. Check that the change starts at that corner.

[Source](../examples/triangle/main.cpp)

## 04 / Tutorial / Draw a textured cube

Run `cube.3dsx`. The cube has three pairs of faces. A checker pattern stays on each face as the cube turns.

![Textured cube in Azahar](cube.png)

### Follow the data

The example uses 24 vertices. Each face needs its own UV coordinates and color. Six quads produce 12 triangles. The image has 64 texels. Each texel stores one luminance byte.

The camera moves the cube into eye space. The projection divides X and Y by distance. The view makes the upper face visible. The pose turns the side faces toward the camera.

```cpp
constexpr auto rgb = h::times(h::Image0, h::Raster);
constexpr auto look = h::look({{rgb, h::keep(h::Raster)}});
constexpr auto pixels = h::pixels(h::Opaque, h::DepthWritten);
```

### Check the result

Pause the cube. Check the edge between two faces. The nearer face must hide the farther face. Change the dark texel value from 96 to 255. The checks disappear. The face colors remain.

[Source](../examples/cube/main.cpp)

## 05 / Integration / Link a port

Put the CitroGX source in `external/CitroGX`. Use the same 3DS toolchain for the library and the application. Set the options before you add the directory.

```cmake
cmake_minimum_required(VERSION 3.21)
project(Port LANGUAGES C CXX)
set(CITROGX_EXAMPLE OFF)
add_subdirectory(external/CitroGX)
add_executable(port main.cpp)
target_link_libraries(port PRIVATE CitroGX::CitroGX)
ctr_create_3dsx(port NOSMDH)
```

### Start the device

1. Initialize graphics with `gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false)`.
2. Set up the lower screen before you start CitroGX.
3. Call `citrogx::start()` once. If it returns false, stop initialization.
4. Record steps while `aptMainLoop()` returns true.
5. Call `citrogx::stop()` before `gfxExit()`.

### Keep one owner

CitroGX installs GSP callbacks. It controls the top screen and the GPU command buffer. Do not submit other GPU lists or swap the top screen during a session. Use one thread for the public draw calls.

### Check the first build

Copy the triangle example to `main.cpp`. Build the port target. Check the picture before you connect a game camera or load an external model.

[Source](../examples/triangle/main.cpp)

## 06 / Hardware / GameCube and Wii

GX is the source graphics interface. On GameCube, Gekko runs the game. The graphics hardware in Flipper consumes a stream of commands. Wii uses Broadway and graphics hardware in Hollywood.

### From the CPU to a pixel

The CPU sets vertex formats, matrices and material state. It supplies vertex data or indices. A display list can group commands for reuse. The GPU interprets the draw in the current state.

| Source stage | What it supplies to the next stage |
| --- | --- |
| Command processor | Vertex attributes from the stream and arrays. |
| Transform unit | Projected positions, lighting and texture coordinates. |
| Rasterizer | Interpolated attributes for each covered sample. |
| Texture environment (TEV) | RGB and alpha from textures, constants and prior results. |
| Pixel engine | Depth, blending and writes to the embedded frame buffer. |

### Why the order matters

A later draw can sample a copy of the embedded frame buffer (EFB). A transparent surface can depend on the color behind it. Preserve the order of these operations when you group draws.

### What the port needs

Read the state at each draw. Record its inputs and outputs. A function name alone cannot tell you which texture matrix, alpha test or depth mask the draw used.

[Source](../include/citrogx/hand.hpp)

## 07 / Hardware / CPU work on Wii

Broadway runs PowerPC code. A game can calculate joint transforms, select visible objects and prepare GX work in one update. Separate these tasks before you change the renderer.

### Separate data from instructions

The source can store big-endian numbers, indices and offsets. The 3DS uses little-endian data for the native records. Convert each numeric field by type. Do not reverse an entire vertex or an array of color bytes.

```text
Source index bytes        00 02        big-endian
Index value                   2
Native index bytes        02 00        little-endian
Color bytes          20 40 80 FF       same channel order
```

### Preserve the meaning of a pose

A joint matrix can move vertices into world space or eye space. Check its destination before you set `Pose::eye`. An extra view transform moves the object twice. Use a known joint and a fixed camera to test the result.

### Keep services separate

Hollywood also contains the Starlet processor for system services. CitroGX has no role in Wii operating system calls, input, sound or storage. Adapt those interfaces in the application.

### Test one object

Use one mesh with a known origin. Trace its vertex positions, index order and transforms. Add skinning only after the rigid mesh matches the reference.

[Source](../include/citrogx/native_format.h)

## 08 / Hardware / ARM11 and PICA200

The recording thread stores a description of each draw. The worker reads that description. It writes register commands into linear memory. The GPU reads the list after a cache flush.

### Divide the work

| Processor | Work in CitroGX |
| --- | --- |
| ARM11 recorder | Copy camera state. Store draw entries and references. |
| ARM11 worker | Select shaders, prepare palettes and suppress redundant register writes. |
| PICA200 vertex stage | Transform positions and calculate output attributes. |
| PICA200 pixel stages | Sample images, combine values and apply pixel tests. |
| Display hardware | Read the buffer that the presentation queue selects. |

### Know the limits

The engine uses three 2D texture units and six color combiner stages per pass. The vertex program can calculate coordinates and lighting. The pixel stages use fixed operations. You cannot load an arbitrary fragment shader.

### Select a worker

The renderer requests core 2 on New 3DS. If that request fails, it requests the default processor. A fallback thread does not guarantee a frame rate or support for every console model.

### Keep the lower screen independent

The examples use a libctru console on the bottom screen. The engine submits the same top image for both eyes. Version 1.0 produces a single view.

[Source](../src/render.cpp)
## 09 / Porting / Replace a GX draw

Start with one object that has one texture and one vertex color. Freeze the source camera. Record the draw order and the state that the object uses.

### Map the operation

| GX operation | CitroGX action |
| --- | --- |
| GXSetViewport, GXSetScissor | Set `viewport()` and `scissor()` in target pixels. |
| GXSetProjection | Convert the depth range. Pass the matrix to `camera()` or `flat()`. |
| GXLoadPosMtxImm | Put the transform in `Pose::now`. Set the destination space. |
| GXLoadTexObj | Bind a prepared `native::Image` to `Surface::image`. |
| GXSetTevColorIn, GXSetTevColorOp | Rebuild the color equation with `hand` operations. |
| GXSetZMode, GXSetBlendMode | Select tests and writes with `hand::pixels()`. |
| GXBegin, GXEnd | Fill a vertex range. Submit one `batch()`. |
| GXCallDisplayList | Extract the geometry and material state. Submit the prepared mesh. |
| GXCopyTex | Select a copy type and rectangle. Check the sampled result. |

### Test the replacement

Start with a constant color. Add vertex color, then texture, then alpha. Compare the same pose after each change. A missing face with a constant color points to geometry, culling or depth. Check those first.

Use this table to match the results of the draw calls. The library has no entry points with GX names.

[Source](../src/painter.cpp)

## 10 / Porting / Rebuild a TEV material

Write the source RGB equation and the alpha equation separately. Count the texture samples. Preserve each clamp that can change the result.

### Work one pixel

In the cube, `Image0` supplies luminance. `Raster` supplies the face color. The RGB operation multiplies the two inputs. Alpha passes through from the face.

```text
Face RGB          (72, 200, 255)
Light texel       255 / 255       ->  (72, 200, 255)
Dark texel         96 / 255       ->  (27,  75,  96)  approximate
Face alpha        255             ->  255
```

### Select the operations

| Helper | Result before hardware limits |
| --- | --- |
| keep(a) | a |
| times(a, b) | a * b |
| mix(a, b, c) | a * (1 - c) + b * c |
| timesAdd(a, b, c) | a * b + c |
| addTimes(a, b, c) | (a + b) * c |
| addSigned(a, b) | a + b - 0.5 |

### Handle a larger expression

Source TEV programs can use up to 16 stages. For a seventh target stage, first remove unused terms. Bake static terms on the host. If you split a pass, test alpha, depth writes and rounding at the split.

[Source](../include/citrogx/hand.hpp)

## 11 / Porting / Prepare a model

Use the model format only when you control the data producer. The renderer uses offsets directly. Validate input before you give any pointer to the renderer.

### Write the records

1. Write the `native::Model` header. Use `kModelMagic` and `kVersion` from the header file.
2. Store an array of `Shape` records. Set the vertex stride and flags from the same layout.
3. Write 16-bit indices. Check each index against the vertex count.
4. Split the index range into groups. Give each group a palette of up to 20 matrices.
5. Align the GPU data to 128 bytes. Check the address after you load the file.

### Reject a range that cannot fit

```cpp
bool fits(std::size_t size, std::size_t offset,
          std::size_t count, std::size_t stride) {
    return stride != 0 && offset <= size &&
           count <= (size - offset) / stride;
}
```

Use the file length for `size`. Check the alignment and the index values separately. Check each group against the shape. Check each palette entry against the pose. The range test alone cannot prove these conditions.

### Keep a format version

The native data format uses version 3. The library uses release 1.0. Keep the two numbers separate. Rebuild the data when a format change requires it.

[Source](../include/citrogx/native_format.h)

## 12 / Porting / Tile an image

Use a power of two from 8 to 1024 for each stored dimension. `keepImage()` takes the base-2 logarithms. For an 8 by 8 image, pass 3 and 3.

### Find a texel

The GPU reads tiles of 8 by 8 texels. Each tile uses Morton order. Interleave the low three bits of the column and row. The column supplies bits 0, 2 and 4. Count rows from the bottom.

```text
column = 3       011     spread = 000101
row    = 2       010     shifted = 001000
tile index                         001101 = 13
```

### Select the byte offset

For L8, index 13 selects byte 13. For RGBA8, multiply the index by four. For packed or compressed data, use the packing rules for that format. The texel index alone is insufficient.

### Keep the offset base

`Image::data` is a signed byte offset from the image record to the pixels. If you move the record alone, recalculate the offset. Keep the pixel address aligned to 128 bytes. A misaligned image can produce a white surface.

[Source](../examples/cube/main.cpp)

## 13 / Geometry / Set a camera

The renderer uses row-major matrices. An affine matrix has three rows. Column 3 contains the translation. The camera looks along the negative Z axis.

### Derive the projection

In the cube example the near distance is 1. The far distance is 10. The aspect ratio is 400 / 240. The projection uses a vertical scale of 2.

```text
x_clip = (2 / aspect) * x       w_clip = -z
y_clip = 2 * y                  z_clip = -(z + 10) / 9
z_eye         z_clip / w_clip         stored depth
 -1                 -1                     1
-10                  0                     0
```

The GPU uses a depth scale of -1. A larger stored value is nearer. The renderer rotates the projection for the top LCD. Do not rotate the application projection a second time.

### Select the space

| Call or field | Meaning |
| --- | --- |
| camera(slot, view, projection) | Use the slot to match a camera across steps. |
| world() | Subtract `origin()` from each world position first. |
| eye() | Give positions in eye space. |
| Pose::eye | True if the pose already includes the view transform. |
| flat(projection) | Use an identity view for a screen layer. |

[Source](../src/matrix.hpp)

## 14 / Geometry / Move a mesh

The application supplies the pose. The worker prepares matrices for the GPU. Each palette entry uses three rows of four floats.

### Choose the draw call

| Call | Data and use |
| --- | --- |
| batch() | Supply a vertex array. Use triangles, a strip, a fan or quads. |
| batch() with indices | Give a count of 16-bit indices. Use three indices per triangle. |
| mesh() | Give a model, shape index, surface and pose. A replacement vertex array is optional. |
| copies() | Give shape 0 with a copy for each matrix in a group. |
| quads() | Reserve four consecutive vertices per quad. Fill them in perimeter order. |

### Supply two poses

Point `now` at the current matrices. Point `before` at the previous matrices. Set `count` to the array length. Set `stamp` and `made` to zero. Give each active step its own pose. The worker writes cache data into that pose.

### Handle a cut

Set `before` to null when an object appears or jumps. For a camera cut, use a separate slot if the new view can resemble the old view. The worker cannot infer every cut from two matrices.

### Check normals

Set `even` to null only if all matrices use uniform scale. For mixed scale, supply one byte per matrix. Set the byte to zero where the renderer must check the scale.

[Source](../src/painter.cpp)

## 15 / Pipeline / Record one step

A step corresponds to one simulation update. A picture is one rendered view. A step can request zero, one or two pictures.

### Select a rate

| Call | Work |
| --- | --- |
| beginStep(0) | Advance the step without a picture. |
| beginStep(1) | Draw the current state. |
| beginStep(2) | Draw an intermediate view, then the current view. |
| picturesForStep(0) | Estimate whether two pictures fit the recent workload. |
| endStep() | Hand the record to the worker. |
| waitRefresh(n) | Wait for absolute refresh count n. |

### Keep the game clock

At 30 updates per second, one update has about 33.3 ms. Two pictures share that interval. Run collision, input decisions and sound events once. Give the renderer the poses for both ends of the interval.

### Measure the output

Two requested pictures do not guarantee two presentations. Read `cadence()` before and after the same workload. Compare changes in `shown`, `intermediate` and `repeats`. Compare the change in `tick` to measure elapsed time.

[Source](../include/citrogx/cadence.hpp)

## 16 / Pipeline / Manage memory

One record holds commands and temporary data for a step. The two allocation regions grow toward each other. An allocation fails if the regions would overlap.

### Choose the allocator

| API | Lifetime and alignment |
| --- | --- |
| keep<T>() | CPU data for the step. Alignment is 8 bytes. |
| vertices<T>() | GPU input for the step. Alignment is 32 bytes. |
| keepImage() | One image level. Pixel alignment is 128 bytes. |
| keepSurface() | A shallow copy. Keep the referenced objects alive. |

### Calculate the base allocation

Three records of 1536 KiB use 4.5 MiB. Four lists of 160 Ki words use 2.5 MiB. These two pools use 7 MiB of linear memory. Add fixed resources, heap use, thread stacks and application data separately.

### Release external memory

Keep external input unchanged until its last submitted use completes. Save `step()` during recording. After `endStep()`, test `drawn(id)` or call `waitDrawn(id)`. On a stall, exit without recycling GPU memory.

Do not free memory from a step allocator. Do not pass the address of a local surface that goes out of scope when the draw function returns.

[Source](../src/record.hpp)
## 17 / Pipeline / Build a command list

The painter walks the record in draw order. It compares the next surface with the current state. It emits only the register writes that the draw needs.

### Read the words

A command starts with a value and a header. The header selects a register, a byte mask and a count of extra values. A flag selects consecutive registers. The writer pads the command to an even word count.

```text
One register      value 0    header
Two registers     value 0    header     value 1    padding
Three registers   value 0    header     value 1    value 2
```

### Upload a palette

One affine matrix uses 12 floats. A group of 20 matrices uses 240 floats. The writer sends each row in W, Z, Y, X order. Keep the input in X, Y, Z, W order. The writer reverses it.

### End the list

The writer appends a finalize command. It adds a second one if necessary to make the list length a multiple of 16 bytes. The worker flushes the used range. The device queues the list for execution.

### Inspect the result

Use `keepLists()` to collect command words. Copy them before the callback returns. A command list contains addresses for one process. Do not run it in another process.

[Source](../src/words.hpp)

## 18 / Pipeline / Check a vertex program

The build assembles `scene.v.pica` and `hand.v.pica` with picasso. The build tools read the assembled instructions and operand descriptors.

### Check both paths

A uniform branch can execute one of two blocks. The checker follows both. It counts writes to each output component. A missing write on one path fails the build. A second write on the same path also fails.

### Specialize a common draw

1. Select a group of shader flags and active texture units.
2. Follow the uniform branches for those flags.
3. Remove calculations that supply no active output.
4. Share instruction sequences across variants.
5. Compare each selected path with its compact instruction sequence.

### Keep a fallback

The output contains the full programs and the added variants. A draw with another key uses the full program. The build rejects a combined program above 512 instruction words.

### Read a failure

If the checker reports an output component, inspect every path to END. Check adjacent MOVA instructions and nested block ends. The checker tests specific rules. It cannot establish that every GPU operation is safe on hardware.

[Source](../tools/scene_paths.py)

## 19 / Pipeline / Transfer and present

GPU completion and LCD presentation are separate events. The device tracks the job queue, the completed lists and the display buffers.

### Follow the last draw

| Event | What changes |
| --- | --- |
| Clear | The device initializes color and depth. |
| List completion | The GPU has consumed that command list. |
| Transfer completion | The display buffer contains the picture. |
| Display swap | The LCD accepts a new buffer. The old buffer can return to the pool. |

### Choose the correct wait

Use `finish()` to wait for submitted lists. Test `stopped()` before you reuse memory. Use `awaitLatest()` if you need the latest presentation. It checks up to seven refreshes. A false result is possible.

### Stop the device

Call `stop()` once after the last submission. The device drains pending work and removes its callbacks. It retains the active LCD buffer for display. A later session can reuse that buffer.

If a job stalls, the renderer retains memory that the GPU can still read. Stop submitting work. Exit the process. Do not restart the renderer after a stall.

[Source](../src/device.cpp)

## 20 / Effects / Draw an interface

Use `flat()` after the world pass. Set the viewport and scissor again. Use an orthographic projection for coordinates in pixels.

```cpp
constexpr float ui[4][4] = {
    {2.f / 400, 0, 0, -1},
    {0, -2.f / 240, 0, 1},
    {0, 0, 1, 0},
    {0, 0, 0, 1}
};
gx::viewport(0, 0, 400, 240);
gx::scissor(0, 0, 400, 240);
gx::flat(ui);
```

### Draw a rectangle

Use `quads<PlainVertex>()` with `eye()`. Give the four corners in perimeter order. Set Z to -0.5. The top left pixel edge maps to (-1, 1). The bottom right edge maps to (1, -1).

### Blend a glyph

Multiply the glyph alpha by the vertex alpha. For straight alpha, select `hand::Over` and `hand::NoDepth`. Draw the background first. Draw the text last. Check edges against a light background and a dark background.

### Undo a group

Call `mark()` before the group. Pass that mark to `rewind()` during the same step. This removes the entries. It does not recover their storage. Set the camera, viewport and scissor again.

[Source](../include/citrogx/render.hpp)

## 21 / Effects / Copy a picture

Record a copy after the source draw and before its first consumer. Set `ImageFrame` on the sampling image. Set `picture` to the copy index.

| Operation | Result |
| --- | --- |
| Copy::Soft | Half resolution along each axis. |
| Copy::Sharp | Full-resolution color. |
| Copy::Depth | Stencil and three depth bytes. |
| keepPicture() | Tiled RGBA8 in 524288 bytes of aligned linear memory. |
| readPicture() | RGB565 in 400 columns of 240 pixels. Each column starts at the bottom. |
| capture() | The displayed view in BGR8. Rows start at the bottom. |

### Check the limits

A step can record up to 24 copy requests. Copies and readbacks share seven split points per picture. An unused copy can be omitted. Set the keep flag if the next step must sample it. A new copy of that type replaces it.

### Read one depth value

Call `askDepth(x, y)` during recording. Keep its question number. Poll `depthAnswer()` in later steps. A false result leaves the destination unchanged. Request at most 64 points per step.

The query converts the stored depth. It returns 0 at the near plane and 0xFFFFFF at the far plane. This result has the opposite direction to the depth test.

[Source](../src/device.hpp)

## 22 / Effects / Use masks and shadows

Use the stencil when one draw must limit a later draw. The depth buffer stores 24 bits of depth and eight bits of stencil.

### Select an operation

| Operation | Use |
| --- | --- |
| Marks::Set | Set the selected bit on a depth pass. |
| Marks::Where | Draw where any stencil bit is set. |
| Marks::Number | Write a byte instead of selecting a bit. |
| readMarks() | Read a range of columns. Use multiples of eight for the start and width. |

### Make a silhouette

Select a cell with `silhouette(n)`. Use indices 0 to 7. Draw the shape in a 128 by 128 cell without depth. Call `picture()` to restore the main target. Set the camera again. Use `inSilhouette()` to map local UV coordinates into the atlas.

### Apply a zone

Call `zone()` with a mask and an eye-to-texture matrix. Reserve bit 7 for the inside pass. The mask needs one unit and one stage. Test `zoneTookFog()` after the draw. Clear the bit after use. Pass null to disable the zone.

### Draw mist

Use `mistQuads()` for groups of up to 128 quads. A group of 48 or more can use a smaller target. Use `directMist(true)` to compare the result on the main target.

[Source](../include/citrogx/zone.hpp)

## 23 / Diagnostics / Find a drawing fault

Keep the same camera, input sequence and resources for each test. Change one condition. Compare a complete picture before you compare timing.

| Symptom | First check |
| --- | --- |
| Blank screen | Confirm `start()` succeeded. Check the viewport, scissor and projection. |
| White surface | Check the image pointer, offset, format and address. Read `crooked`. |
| Missing draw | Read `lost`. Check stride, group size, counts and available command words. |
| Missing mask | Count active stages and texture units. Check stencil ownership. |
| Wrong depth | Check the projection sign and depth writes. Reverse the query scale for comparison. |
| Repeated picture | Read `late`. Compare build and GPU time with the refresh interval. |

### Separate the costs

Call `numbers(true)` to start an interval. Read `numbers()` at the end. Transfer and clear time are part of GPU time. Do not add them again. Draw counts can refer to a later picture than the display counters.

### Report a fault

Give the tag, compiler version, console model or emulator version, input steps and first incorrect picture. Attach a small test with generated data. Do not attach a game file or an unfiltered memory dump.

[Source](../include/citrogx/cadence.hpp)

## 24 / Internals / Trace a shader input

The scene program reads a position from v0. Register v1 stores a normal or a displacement. Its W component can select the first row of a matrix. The meaning depends on the vertex layout.

### Locate the uniform

| Rows | Scene data |
| --- | --- |
| 0 to 59 | Up to 20 affine matrices in eye space. |
| 60 to 63 | Projection. The screen path includes a rotation. |
| 64 to 72 | Three rows for each texture unit. |
| 73 to 78 | Fog, color range, material factors and ambient color. |
| 79 to 82 | Position and color for each of two lights. |
| 83 to 87 | Four channel selection rows and one displacement row. |

### Trace matrix 7

Multiply the local palette index by three. Matrix 7 starts at row 21. The vertex program uses rows 21, 22 and 23. A translation occupies the fourth component of each row. Index 20 would select the projection. Reject it.

### Check the normal

For uniform scale, normalize the transformed direction. For nonuniform scale, use the inverse transpose. Otherwise the direction can tilt toward the stretched axis. The light response then changes when the model changes scale.

[Source](../src/shaders/scene.v.pica)

## 25 / Internals / Decode a register write

Read a command as 32-bit words. The first value precedes the header. The mask selects the bytes to change. The extra count excludes the first value.

```text
Target       FloatIndex = 0x02C0
Byte mask    0xF
Extra words  0
Header       (0xF << 16) | 0x02C0 = 0x000F02C0
```

### Trace a row upload

The first write selects a uniform row. The next command supplies four floats to `FloatData`. Bit 31 of the header stays clear. All four values go to the same register. The device advances the uniform position.

For one row, the writer emits two words for the index and six for the data. The sixth data word is padding. Count the header when you calculate the length.

### Check state reuse

The painter stores the last values of the combiner registers. For one stage, it finds the first and last changed word. It writes that range with consecutive register numbers. Identical values need no new write.

Compare the records before and after a material change. If only the constant changed, check that the new register range includes the constant word.

[Source](../src/words.hpp)

## 26 / Internals / Keep a texture resident

A file in linear memory can supply several draws. The renderer can keep a copy in video memory. The original range must stay valid while the GPU can still read it.

### Register an immutable range

1. Load and validate the bytes in linear memory.
2. Flush the CPU data cache for the range.
3. Call `fileLoaded(address, bytes)`.
4. Submit the draws that use the data.
5. Wait for the last use. Check for a stall.
6. Call `memoryTaken(address, bytes)` before you change or release the range.

### Follow a miss

If the cache has no copy, the GPU can read the linear source. The worker records a request. At the next cache update it checks the registered range again. It rounds transfers to 16 bytes and allocations to 128 bytes.

### Test the cache

Use `useVideoMemory(false, false)` as a baseline. Enable the image cache alone. Repeat the same scene. Then test the mesh cache alone. Read `images`, `meshes` and `freeBytes`. Compare GPU time after the same number of warm-up steps.

If a texture changes after reuse, inspect invalidation first. Two resources can occupy the same address at different times.

[Source](../src/video.cpp)

## 27 / Internals / Port a Wii screen effect

Consider a Wii draw that copies a region of the EFB and samples it behind a menu. The input is the rendered scene. The output is a second draw that uses that scene as a texture.

### Identify the dependency

Record the last world draw before the copy. Record the source rectangle and the sampling coordinates. Check whether the menu reads the current picture or a frozen image from an earlier step.

### Convert coordinates

For a source viewport of 640 by 480 pixels, a full stretch to 400 by 240 uses unequal scales. That can distort a circle. To retain a 4:3 view, use a width of 320 and an X offset of 40. Apply the same transform to the scissor.

```text
source        (x, y) = (160, 120)
scale         240 / 480 = 0.5
destination   (40 + 160 * 0.5, 120 * 0.5) = (120, 60)
```

### Select the copy

Use `Copy::Sharp` for a full-resolution copy. Set the keep flag for a later step. Use `keepPicture()` for an independent buffer if another effect must replace the same slot. Verify UV corners with four different colors.

Check the source alpha and filter separately. A hardware copy can include operations that require another pass in the port.

[Source](../src/painter.cpp)

## 28 / Reference / Check the implementation

Use the tagged source for version 1.0. The current branch can contain later changes. Each source link in this manual points to the tag.

### Find the code

| File | Responsibility |
| --- | --- |
| render.cpp | Step storage, lifetime, cameras and draw records. |
| painter.cpp | State changes, draw order, shader selection and lists. |
| device.cpp | Events, transfers, depth queries and display swaps. |
| video.cpp | Immutable ranges and VRAM cache entries. |
| native_format.h | Binary layouts, alignment and material indices. |
| hand.hpp | Material equations and pixel state. |

### Hardware references

Rodrigo Copetti describes the source processors and graphics pipelines in these articles. The references describe hardware. The source files specify the limits of CitroGX.

[GameCube architecture](https://www.copetti.org/writings/consoles/gamecube/)

[Wii architecture](https://www.copetti.org/writings/consoles/wii/)

[Nintendo 3DS architecture](https://www.copetti.org/writings/consoles/nintendo-3ds/)

[libctru source and API](https://github.com/devkitPro/libctru)

[Source](../LICENSE)
