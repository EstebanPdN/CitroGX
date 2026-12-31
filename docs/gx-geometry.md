# Native geometry

Use [geometry.hpp](../include/citrogx/gx/geometry.hpp) to generate 16-bit draw indices or copy a group of triangle strips as a single block. The routines use C++17, caller-owned memory and the standard library. They perform no allocation or GPU calls.

## Expand a primitive

The input consists of vertex records in draw order. `base` is the position of the first record in your vertex buffer. The destination capacity counts 16-bit elements. A failed write leaves the destination unchanged.

```cpp
#include <citrogx/gx/geometry.hpp>
#include <array>

namespace geo = citrogx::gx::geometry;

bool makeQuad(std::array<std::uint16_t, 6>& indices) {
    static_assert(geo::indexCount(geo::Primitive::Quads, 4) == 6);
    return geo::writeIndices(geo::Primitive::Quads, 4, 8, indices.data(), indices.size());
}
```

This quad gives the triangles `8 9 10` and `8 10 11`. The last referenced vertex must be at most 65,535. An independent draw can address 65,536 vertices when it starts at zero.

| Primitive | Required vertex count | Output indices |
| --- | --- | --- |
| Triangles | Positive multiple of 3 | n |
| TriangleStrip | At least 3 | 3 × (n − 2) |
| TriangleFan | At least 3 | 3 × (n − 2) |
| Quads | Positive multiple of 4 | 6 × (n / 4) |
| Lines | Positive multiple of 2 | n |
| LineStrip | At least 2 | 2 × (n − 1) |
| Points | At least 1 | n |

`indexCount` returns zero for an invalid primitive, an incomplete primitive or a count outside the range. Lines and points retain their topology. The caller selects the appropriate draw mode.

## Copy a group of strips

A `BlockWriter` stores one triangle batch or a series of strips with a common record stride. Each strip starts its winding at zero. A short strip of one or two records advances the next strip's base and emits no triangles. Repeated indices are legal.

```cpp
#include <citrogx/gx/geometry.hpp>
#include <array>
#include <cstring>

namespace geo = citrogx::gx::geometry;

bool copyStrips(std::array<std::uint16_t, 9>& indices) {
    std::array<std::uint8_t, 64> scratch{}, resident{};
    geo::BlockWriter writer;
    writer.reset(scratch.data(), scratch.size());
    const std::uint16_t first[] = {3, 8, 5};
    const std::uint16_t second[] = {2, 9, 7, 1};
    auto add = [&](const auto& records) {
        if (!writer.begin(geo::Primitive::TriangleStrip, sizeof records / sizeof records[0])) {
            return false;
        }
        auto* bytes = writer.reserve(sizeof records);
        if (!bytes) return false;
        std::memcpy(bytes, records, sizeof records);
        return true;
    };
    if (!add(first) || !add(second)) return false;
    const auto size = writer.finish();
    if (!size) return false;
    std::memcpy(resident.data(), scratch.data(), size);
    const auto block = geo::Block::open(resident.data(), size, sizeof(std::uint16_t));
    return block && block.indices() == indices.size() && block.write(0, indices.data(), indices.size());
}
```

The output references the seven records in sequence. It gives `0 1 2`, `3 4 5` and `5 4 6`. The values inside the records can address independent arrays for position, colour or texture coordinates.

Call `begin` for each strip before reserving its records. Fill all reserved bytes. An error invalidates the recording. Call `reset` to start again. `finish` returns zero on failure or the exact number of bytes to copy. The writer checks the total payload size against the total record count. The caller supplies the same stride for every record and checks each source array.

### Memory layout and lifetime

| Region in memory order | Size in bytes |
| --- | --- |
| Vertex records | Vertex count × stride |
| Zero padding | 0–31 |
| Strip lengths, last strip first | 2 × strip count |
| Vertex count | 2 |
| Strip count | 2 |

Counts and strip lengths use native byte order. A strip count of zero identifies triangles. The 16-bit count fields limit a block to 65,535 records. Its total size is a multiple of 32 bytes. The caller supplies any alignment required for a GPU transfer.

`Block::open` checks the size, vertex count, supplied stride, strip table and sum of strip lengths. Supply the stride from the original layout. Padding can give different layouts the same total size. Keep the source bytes immutable and alive until the last use of the borrowed view. Open a fresh view after copying or changing them. On a separate rendering thread, publish the complete block before its draw and order invalidations with the work that consumes it.

## Check an indexed attribute

`sourceExtent` scans one index field in a strided record stream. It accepts U8, native U16 and big-endian U16 fields, including unaligned fields. It rejects a truncated record, a field that crosses a record boundary and an overflowing byte calculation. On failure the output parameter stays unchanged.

For indices `0, 3, 1`, a source stride of 8 bytes and a 6-byte element, the required extent is 30 bytes. A zero source stride selects a constant element and needs 6 bytes. Compare the extent with the actual size of the attribute array before reading it. Recompute bounds when the index records, stride or element format change. Changes to the attribute values still require an update of the vertex buffer.

The [geometry contract](../tests/gx_geometry_contract.hpp) covers winding, offsets, copy and reuse of scratch storage, malformed blocks, mixed index widths, limits and failure without a partial write.
