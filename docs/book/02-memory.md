# Memory

![Blocks of memory in two rows, and one red block between them](img/open-02.svg)

**The GPU reads physical memory without the cache of the processor. If a buffer is in the incorrect memory, or if its data is still in a cache, the picture is incorrect or the GPU stops.**

A program on the 3DS uses three types of memory. Only the processor can use the *heap*. The *linear* heap has one physical block behind each buffer, thus the GPU can read it. *Video memory* (VRAM) is adjacent to the GPU. It is small and fast. This table gives the addresses.

| Memory | Physical address | Address in a program | Size | Use |
|---|---|---|---:|---|
| Heap | none for the GPU | 0x08000000 | set by the program | Game data |
| Linear | 0x20000000 | 0x30000000 or 0x14000000 | 128 or 256 MB, shared | Vertices, textures, lists |
| VRAM, bank A | 0x18000000 | 0x1F000000 | 3 MB | Targets, textures |
| VRAM, bank B | 0x18300000 | 0x1F300000 | 3 MB | Targets, textures |

*Table 2.1. The memory that a renderer uses. The GPU registers hold physical addresses. Most registers hold the address divided by 8.*

## Short command queue

Set `-DCITROGX_SHORT_QUEUE=ON` when the game limits the number of pictures
in flight and needs more linear memory. The worker waits for a list to finish
before it writes to the same slot again. Two lists of 160 × 1024 words save
1,280 KiB compared with four lists. Each picture still has the same space
for commands. The three step buffers and the LCD buffers stay the same.
If the worker often waits for the GPU, compare the two builds on the same
scene before choosing the shorter queue.

## Which memory to use

[Figure 2.1](img/memory-paths.svg) shows the paths. The processor writes linear memory through its cache. The GPU reads linear memory directly, and it has a fast path to VRAM.

![Boxes for the processor, its cache, linear memory, the GPU and VRAM, with arrows](img/memory-paths.svg)

*Figure 2.1. The paths between the units. The red arrow is the flush of the cache. Without it, the GPU reads old data.*

Put each target in VRAM. The GPU cannot draw to linear memory. Put all data that the processor writes in linear memory: vertices of particles, matrices, lists, new textures.

You can put a texture in the two memories. The difference is speed. The gc3ds project measured the same texture in linear memory: it was 2.5 to 3.6 times slower. A game has more textures than 6 MB. Thus a renderer must select. [Chapter 19](19-texture-cache.md) shows a cache that moves the textures of the current scene to VRAM.

> [!CAUTION]
> Do not write to VRAM addresses from the processor. The program can stop. Use a copy command of the GPU to fill VRAM.

## The memory of one picture

A picture of a game uses all types of data. The next figure gives the memory that the GPU reads and writes for the woods of [Figure 1.1](img/tp-woods-large.jpg).

```bars KiB
Textures             3199
Vertices             865
Color and depth      750
LCD buffer           281
Commands             256
Indices              75
```

*Figure 2.2. The memory of one picture of Twilight Princess: 66 textures, 24,000 vertices and 384 draws.*

Textures are the largest part. In this version of the port, only 3 of the 66 were in VRAM. The GPU does not read all their bytes. It reads the level and the area that each pixel must have, and [Chapter 19](19-texture-cache.md) shows a map of this traffic.

The GPU reads some vertices two times: for the figure and for its shadow. Thus it reads 1,406 KiB from the 865 KiB.

## The map of the engine

The engine allocates its buffers in `start()`. [Figure 2.3](img/vram-map.svg) shows their positions in the two banks.

![Two bars, one for each bank, divided into buffers](img/vram-map.svg)

*Figure 2.3. VRAM after `start()` with the memory for effects. The drawing has the correct scale. The free part holds copies of textures and models.*

The color target and the depth target are in different banks. The GPU reads and writes the two for each pixel, and the two banks can operate at the same time.

The other buffers have one purpose each. This table gives it.

| Buffer | Content | Chapter |
|---|---|---|
| Soft, sharp and depth copy | The picture at one moment. Water, heat and depth of field read it. | [9](09-copies.md), [28](28-depth-of-field.md), [30](30-refraction.md) |
| Silhouettes | Eight small pictures of 128 × 128 pixels for shadows | [25](25-shadows.md) |
| Mist | A small picture for smoke | [31](31-mist-and-particles.md) |
| Glow | Four small pictures for bloom and corner shade | [26](26-bloom.md), [27](27-occlusion.md) |
| LCD buffers | One picture on the screen, one in the queue, one in work | [18](18-two-pictures.md) |

*Table 2.2. The buffers of the engine after the two targets.*

Each row of the target has 256 pixels, although the screen uses only 240. This costs 50 KiB for the two targets. In return, the GPU can read the target as a texture of 256 × 512, because its rows have the width of a texture. Bloom, corner shade and depth of field use this. No copy of the scene is necessary for them.

## The cache

The ARM11 keeps writes in its cache. The GPU reads the memory behind the cache. Do these steps for each buffer that the processor writes.

1. Write the data.
2. Flush the range with `GSPGPU_FlushDataCache()`.
3. Start the GPU work.
4. Do not change the data before the GPU stops its work on it.

The engine flushes the buffers that it owns: step vertices, step images and lists. Flush your own buffers one time, after you load them.

Step 4 is as important as step 2. The GPU draws a picture up to two steps after the record. If the game writes new vertices into the same buffer, the GPU can read half of the old data and half of the new data. The engine gives each step its own memory, and `drawn(step)` tells you when the GPU does not use it.

> [!NOTE]
> The time for a flush of 4 KB is 26 µs. The time for a flush of 1 MB is 610 µs. One large range costs less than many small ones. (Measured by gc3ds.)

## Alignment

The units of the GPU read and write memory in blocks. This table gives the alignment that the engine uses.

| Data | Alignment | Cause |
|---|---:|---|
| Texture, vertices, indices | 128 bytes | The converter uses one rule for all GPU data. |
| Targets | 128 bytes | The GPU also reads them as textures. |
| Command list | 16 bytes, and its size too | The command processor reads blocks of 16 bytes. |
| Fill and copy | 16 bytes | The copy units count in blocks of 16 bytes. |

*Table 2.3. The alignment in the engine.*

A texture address with an incorrect alignment can stop the GPU. In this case the engine draws white and counts it in `Numbers::crooked`.

Allocate with `linearMemAlign()` and `vramMemAlign()`. A block in VRAM cannot be in the two banks at the same time. Thus the largest block is 3 MB.

<!-- navigation -->

---

[← One picture](01-one-picture.md) · [Contents](README.md) · [Command lists →](03-command-lists.md)
