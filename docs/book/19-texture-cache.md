# The texture cache

![A large plane with small tiles. Seven red tiles have copies on a smaller plane above it](img/open-19.svg)

**Textures come from a file into linear memory, but the GPU reads them faster from VRAM. The engine makes the copies when a texture is in use.**

## Why the copies are important

A game has more textures than VRAM can hold. The files thus go to linear memory, which is large and slow. On a New Nintendo 2DS XL, a texture in linear memory costs 2.5 to 3.6 times more time than in VRAM.

The last frame in [Chapter 10](10-cost.md) shows the effect in a game. The port of Twilight Princess had 7 of 216 large textures in VRAM, and later 95 of 103. The data from linear memory went from 1.99 MB to 0.36 MB for each picture.

[Figure 19.1](img/tp-path-before-bytes.jpg) shows where the GPU reads these bytes. The two pictures show the same path. Two versions of the port made them.

| November | December |
|---|---|
| ![Link on a dark path in the woods, with a map at the left](img/tp-path-before.jpg) | ![Link on the same path, nearer to the bright rock wall](img/tp-path-after.jpg) |
| ![A map of blocks. The trees are yellow and orange, the ground is green](img/tp-path-before-bytes.jpg) | ![A map of blocks. Most of them are dark blue, some are green](img/tp-path-after-bytes.jpg) |

*Figure 19.1. Texture data from linear memory for each block of 8 × 8 pixels. Each step from blue to green, yellow and orange is two times more data.*

The first version had textures with 16 and 32 bits for each texel. In the second one, almost all textures of the world have ETC1 with 4 or 8 bits. The world reads 24 bytes for each pixel in the first picture and 3.6 bytes in the second one. Its draws went from 31.7 ms to 10.8 ms. A part of this gain comes from the different camera.

A game can select the textures for VRAM itself. But this list changes with each room, each figure and each effect. The engine makes the list from the draws.

## Tell the engine what is fixed

A copy is correct only if the source does not change. The engine cannot see a change, because the processor writes directly into memory. Thus the game tells the engine about each file. This table gives the functions.

| Function | Call it |
|---|---|
| `fileLoaded(at, size)` | After you read a file and flush it. From this time, the engine can copy each part of it |
| `memoryTaken(at, size)` | Before you write different data into the memory, or free it |
| `useVideoMemory(images, meshes)` | To disable the copies when you look for an error |

*Table 19.1. The functions for the cache.*

Data from `keepImage()` and `vertices()` is never in a file, thus the engine does not copy it. The scenes of this book are not files, but their shapes and textures stay the same after the start. The scenes call `fileLoaded()` for them too:

```cpp examples/scenes/kit.hpp
inline void share(const void* data, std::size_t size) {
    GSPGPU_FlushDataCache(data, std::uint32_t(size));
    gx::fileLoaded(data, size);
}
```

## A wish and a load

The painter asks for the address of a texture during a draw. If a copy is in VRAM, the painter writes the address of the copy. If not, it writes the address in linear memory and puts the texture on a list of wishes. The draw does not wait. [Figure 19.2](img/cache-cycle.svg) shows the full cycle.

![Four boxes in a row: picture N, picture N + 1, next pictures, 60 pictures idle](img/cache-cycle.svg)

*Figure 19.2. A texture goes to VRAM one picture after its first use.*

At the start of the next picture, the cache finds space for the wishes and adds one copy job for each. These jobs run before the list, thus the list can already use the new addresses. The next table shows the first pictures of the island scene.

| Picture | Textures in VRAM | KiB |
|---|---:|---:|
| 1 | 0 | 0 |
| 2 | 6 | 207 |
| 3 | 8 | 335 |
| 4 | 12 | 564 |
| 5 and later | 12 | 564 |

*Table 19.2. The scene has all its textures in VRAM after four pictures, or 0.07 seconds.*

## Limits

VRAM also holds the targets and the LCD buffers. The cache gets the space that stays free, and it must not stop the game. This table gives its limits.

| Limit | Value | Cause |
|---|---:|---|
| Space, with bloom and corner shade | 2,688 KiB | [Figure 2.3](img/vram-map.svg) shows the other parts |
| Data for each picture | 256 KiB | A copy goes at 600 to 900 MB/s, thus this uses 0.4 ms or less |
| Copies for each picture | 12 | Each copy is a job with an interrupt |
| Vertices and indices | 1,536 KiB | Textures get more from VRAM than vertices |
| Pictures without use | 60 | After one second, a copy can go away |

*Table 19.3. The limits of the cache. One texture can be larger than 256 KiB, if it is the only copy of its picture.*

If VRAM is full, the cache removes the copies that had no use for 60 pictures. If this is not sufficient, the texture stays in linear memory. The picture is correct in all cases. Only the time changes.

## Textures with four bits

The formats ETC1, L4 and A4 have four bits for each texel. The engine never copies them to VRAM. The cause is a test on a New Nintendo 3DS. In one room of the Wind Waker port, the GPU stopped with 58 ETC1 and 13 L4 textures in VRAM. The command list was correct, word for word. With these textures in linear memory, the game continued through the room.

This does not show which texture caused the stop, or why. The rule stays until a test finds the cause. ETC1 has the smallest data for each texel, thus the loss is small.

## The small cache in the GPU

The GPU has its own cache for texels, and it does not know about any of this. It holds blocks of texels by address. If the address of a unit changes, the GPU can continue to use the blocks of the old texture.

> [!CAUTION]
> Empty the cache of the GPU before the first draw with a different texture address. Set bit 16 of the register 0x080. If you do not, parts of one texture can show in a different one.

On a New Nintendo 3DS, a figure of the Wind Waker port had gray eyebrows. The eyebrows showed the texels of the texture before them. The next table gives the number of pictures with this fault in two scenes.

| Scene | Before the correction | After it |
|---|---:|---:|
| The house of Link | 13 of 40 | 0 of 40 |
| The pier | 4 of 40 | 0 of 40 |

*Table 19.4. Two words in the list correct the fault.*

The painter compares the address and the format of each unit with those of the last draw. If one is different, it writes two words:

```cpp src/material.cpp
if (newImage_) {
    w_->one(reg::UnitConfig, 1u << 16, 4);
    newImage_ = false;
}
```

The same command comes after each change of the target, because a target can be a texture of the next draw.

<!-- navigation -->

---

[← Two pictures for each step](18-two-pictures.md) · [Contents](README.md) · [The software PICA200 →](20-software-pica.md)
