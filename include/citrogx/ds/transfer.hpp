// Move rows of an ARGB8 DS picture into a tiled PICA200 RGBA8 texture.
#ifndef CITROGX_DS_TRANSFER_HPP
#define CITROGX_DS_TRANSFER_HPP

#include <cstddef>
#include <cstdint>

namespace citrogx {
namespace ds {

// Convert a top-left origin to the PICA200 bottom-left origin. Return an
// offset in texels. Both dimensions must be multiples of eight. The caller
// supplies coordinates inside the texture.
inline std::size_t tiledOffset(unsigned width, unsigned height, unsigned x, unsigned y) noexcept {
    const unsigned row = height - 1 - y;
    const unsigned low = (x & 1u) | ((row & 1u) << 1) | ((x & 2u) << 1) | ((row & 2u) << 2) |
                         ((x & 4u) << 2) | ((row & 4u) << 3);
    return std::size_t(row & ~7u) * width + (x & ~7u) * 8 + low;
}

// Write one eight-texel segment into a single 8x8 tile. At twice the
// source size, each input supplies four contiguous Morton texels. The
// caller selects a source row in [0, 8/Scale), counted from the top.
template <unsigned Scale>
inline void tileRow(const std::uint32_t* source, std::uint32_t* tile, unsigned row) noexcept {
    static_assert(Scale == 1 || Scale == 2, "DS texture scale must be 1 or 2");
    static constexpr unsigned lane[] = {0, 1, 4, 5, 16, 17, 20, 21};
    const unsigned y = lane[8 - Scale * (row + 1)] * 2;
    for (unsigned i = 0; i < 8 / Scale; ++i) {
        auto* block = tile + y + lane[Scale * i];
        const std::uint32_t pixel = source[i];
        const std::uint32_t rgba = (pixel >> 24) | (pixel << 8);
        for (unsigned j = 0; j < Scale * Scale; ++j) {
            block[j] = rgba;
        }
    }
}

// Supply separate buffers for 256x192 source pixels and a square texture
// of side 256*Scale. Only source rows [first, end) and their destination
// texels participate. Padded rows and other bands keep their previous values.
template <unsigned Scale>
inline void tileFrameRows(const std::uint32_t* source, std::uint32_t* texture, unsigned first,
                          unsigned end) noexcept {
    static_assert(Scale == 1 || Scale == 2, "DS texture scale must be 1 or 2");
    const unsigned span = 8 / Scale;
    const unsigned columns = 256 / span;
    for (unsigned y = first; y < end && y < 192; ++y) {
        const auto* line = source + 256 * y;
        auto* tiles = texture + (columns - 1 - y / span) * columns * 64;
        for (unsigned x = 0; x < columns; ++x) {
            tileRow<Scale>(line + x * span, tiles + x * 64, y % span);
        }
    }
}

} // namespace ds
} // namespace citrogx
#endif
