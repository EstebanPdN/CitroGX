# The native format

![Six layers in a stack: header, shapes, vertices, materials, images and pixels](img/open-15.svg)

**A model file has the same layout as the memory of the GPU. The game loads it and draws it with no conversion.**

## Convert before the game starts

A model from a different console has big-endian numbers, strips of triangles and its own texture tiles. A conversion on the console uses time and a second block of memory. Thus a program on the computer does it one time, before the game goes to the console.

The engine reads the result. The file `native_format.h` gives each record, its size and its limits. Each port supplies a converter for its source format. For Nintendo 64 models, see the [Fast3D converter](../../tools/n64/README.md).

## One file

A file has two parts. The processor reads the first part, and the GPU reads the second part. [Figure 15.1](img/model-file.svg) shows the records.

![A row of boxes from the model record to the texels. Arrows go from the shapes to groups, clusters and vertices](img/model-file.svg)

*Figure 15.1. The records of a model. An arrow is an offset in bytes from the start of the file.*

The format has four rules:

- **Numbers are little-endian.** This is the order of the processor and of the GPU.
- **Links are offsets.** They stay correct at each address in memory. The offset 0 shows that a record is not there.
- **GPU data starts at `gpuStart`.** Vertices, indices and textures start at multiples of 128 bytes.
- **Records have a fixed size.** The header holds the number of records of each type.

This is all the work that a game does for a model:

```cpp
auto* file = static_cast<std::uint8_t*>(linearMemAlign(size, native::kGpuAlign));
readFile(name, file, size); // A function of the game.
const auto& model = *reinterpret_cast<const native::Model*>(file);
if (model.magic != native::kModelMagic || model.version != native::kVersion) {
    return nullptr; // The file is not a model of this version.
}
GSPGPU_FlushDataCache(file, size);  // Write the data from the processor cache to memory.
citrogx::fileLoaded(file, size);    // Permit copies in VRAM.
```

> [!CAUTION]
> Make sure that all offsets and indices of an unknown file stay in the file. The engine reads them with no test. An incorrect address can stop the GPU.

The last two calls are necessary for all data that the GPU reads. The processor keeps new data in its cache, and the GPU does not see this cache. Without the flush, the GPU reads the old data in memory.

## Vertices

A vertex starts with three floats for the position. All other parts are optional, and their sequence is always the same. The next figure shows the layouts of the engine.

![Six rows of colored boxes. Each row starts with a position of 12 bytes and ends at 16 to 40 bytes](img/vertex-layouts.svg)

*Figure 15.2. The bytes of six vertex layouts. The first four are for shapes that the program makes in each step.*

The second slot has 8 bytes and two functions. In a model it holds the normal and the number of a matrix. In a batch it holds the movement since the last step, and [Chapter 18](18-two-pictures.md) uses it.

The numbers in a model are small on purpose:

- **Normal.** Three signed 16-bit numbers. The value 16,384 is 1.
- **Matrix.** Three times its index, because a matrix has three rows in the vertex program.
- **Texture coordinates.** Signed 16-bit numbers. The shape holds the factor for them in `textureStep`.
- **Color.** Four bytes.

The models of a full game show the result. The port of The Wind Waker has 1,848 models with 2.2 million vertices. The next table gives their sizes.

| Bytes for each vertex | 12 | 16 | 20 | 24 | 28 | 32 |
|---|---:|---:|---:|---:|---:|---:|
| Part of all vertices | 0.3 % | 1.2 % | 52.8 % | 42.0 % | 3.5 % | 0.1 % |

*Table 15.1. Vertex sizes in the models of the port. The position uses 12 bytes. In 95 % of the vertices, all other data has 8 or 12 bytes.*

## Indices and groups

The GPU draws a list of triangles from 16-bit indices. Three indices make one triangle, and many triangles can use the same vertex. The GPU keeps the last results of the vertex program. Thus triangles that are near in the list must be near in the model.

A figure with a skeleton has more matrices than the vertex program can hold. The converter divides its triangles into **groups**. Each group uses 20 matrices or fewer, and each group is one draw. The mean in the port is 13.3 matrices for each group.

## Clusters

One model can be larger than the view, such as the ground of a village. The converter divides its indices into **clusters** of 96 triangles or fewer. Each cluster has a box. The engine omits the clusters that are not in the view, and [Chapter 16](16-painter.md) shows how.

## Textures

An `Image` record has 32 bytes. It holds the size, the format, the filter and the distance to the pixels. The distance starts at the record itself, thus a texture can also stay alone in memory. The next table gives the parts that cause most errors.

| Member | Rule |
|---|---|
| `widthLog2`, `heightLog2` | From 3 to 10. The stored size is a power of two from 8 to 1,024 |
| `width`, `height` | The size of the picture. It can be smaller than the stored size |
| `data` | The pixels must start at a multiple of 128 bytes |
| `levels` | The smaller levels follow the first one directly |
| `format` | [Appendix C](c-formats.md) gives the 14 formats |

*Table 15.2. Members of the `Image` record.*

The first row in memory is the top of the picture, at t = 1. If the picture is smaller than its stored size, fill the other texels with copies of its edge. If not, the filter mixes unknown texels into the edge.

## A model from the program

A game can also make a model from a formula. The scenes of this book have no files. The program `examples/scenes` calculates all their vertices and texels when it starts. [Figure 15.3](img/cg-build-5-arms.jpg) shows the robot after each group of shapes.

| Legs, 216 | Body, 1,336 | Rings, 1,672 | Eye, 1,824 | Arms, 2,688 |
|---|---|---|---|---|
| ![Three dark legs on their own](img/cg-build-1-legs.jpg) | ![A round body with lines of triangles, on the legs](img/cg-build-2-body.jpg) | ![Two orange rings around the body](img/cg-build-3-rings.jpg) | ![A round eye at the front](img/cg-build-4-eye.jpg) | ![The full robot with arms and an antenna](img/cg-build-5-arms.jpg) |

*Figure 15.3. The robot, shape by shape. The numbers are the triangles after each step.*

The body is a profile that turns around the vertical axis. The program gives points with a radius and a height, and `turnedCurve()` puts a smooth curve through them:

```cpp examples/scenes/figures.cpp
m.turnedCurve({{0.20f, 0.22f},
               {0.30f, 0.23f},
               {0.345f, 0.36f},
               {0.360f, 0.56f},
               {0.335f, 0.76f},
               {0.27f, 0.90f},
               {0.12f, 0.97f},
               {0.0f, 0.985f}},
              28, 20);
```

The last two numbers are 28 sides and 20 rows. They give 1,120 triangles.

Three functions make all shapes of the scenes: `turnedCurve()` for round bodies, `tube()` for arms and ropes, and `sheet()` for all other surfaces. The function `finish()` writes the result to linear memory and does the flush.

The textures come from the same method. The function `texture()` calls a function of the program for each texel. Then it makes the smaller levels and writes the tiles in the order of the GPU.

<!-- navigation -->

---

[← Materials](14-materials.md) · [Contents](README.md) · [The painter →](16-painter.md)


## Nintendo 64 mesh packs

A build computer can flatten a static display list into indexed triangles. The caller determines part of the input. For example, a triangle with three vertex colors can use the color of its first vertex throughout, or interpolate the three colors. The converter keeps the caller’s geometry flags in the model key so the second conversion cannot reuse the wrong shading.

An N64 pack starts with a 128-byte header. Its vertex contains three signed position components, a matrix selector, two texture coordinates and four color or normal bytes. This gives 16 bytes per vertex. A part selects a material and a run of 16-bit indices. Several parts can share vertices. Each material selects GPU state for the pixel tests and up to six combiner stages. The PICA200 vertex program transforms positions and can calculate a light, reflection coordinates and fog.

The pack can use external C tables or contain all its records. The compiler and linker resolve the pointers in the external tables. Embedded tables use offsets and record numbers. The loader resolves them once when the program opens the bank. The application supplies changing poses and colors at draw time. See [the record definitions](../../include/citrogx/n64.h) and [the 3DS example](../../examples/n64/main.cpp).

### Separate import work from game draws

Build the importer with the host target `CitroGX::Fast3D`. For static models the converter latches the light and model matrix when it loads each vertex. It emits an index into the pose palette. A collision visitor can consume faces in the original order before graphics batching. Use caller-supplied vertices for geometry that changes during play.

The 3DS target `CitroGX::CitroGX` can draw screen rectangles, sprites and models. It accepts native materials and poses. The [equivalence table](../../tools/n64/EQUIVALENCES.md) maps the source operations to the corresponding build step, native API or port responsibility. The [example](../../examples/n64/main.cpp) uses prepared models on the top LCD and dynamic quads on the lower LCD.
