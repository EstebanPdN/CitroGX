// Planar character and object data to native PICA200 textures.
// All memory belongs to the caller. Use disjoint source and destination ranges.
#pragma once

#include "citrogx/native_format.h"
#include <array>
#include <cstdint>
#include <span>

namespace citrogx::snes {

#if defined(__3DS__) && defined(__ARMEL__) && !defined(CITROGX_SCALAR)
namespace tile_detail {
// All possible fades fit in 512 bytes. Preserve expansion before division.
inline constexpr auto levels = [] {
    std::array<std::array<std::uint8_t, 32>, 16> result{};
    for (unsigned level = 0; level < 16; ++level) {
        for (unsigned c = 0; c < 32; ++c) {
            result[level][c] = std::uint8_t((c * 8 + c / 4) * level / 15);
        }
    }
    return result;
}();
} // namespace tile_detail
#endif

// CGRAM words are 0bbbbbgggggrrrrr. Match the port's fades by expanding
// each channel before scaling. The returned 0xRRGGBBAA is a texture word.
constexpr std::uint32_t bgr555(std::uint16_t word, unsigned brightness = 15) noexcept {
#if defined(__3DS__) && defined(__ARMEL__) && !defined(CITROGX_SCALAR)
    const auto& channel = tile_detail::levels[brightness < 15 ? brightness : 15];
    return (std::uint32_t(channel[word & 31]) << 24) |
           (std::uint32_t(channel[(word >> 5) & 31]) << 16) |
           (std::uint32_t(channel[(word >> 10) & 31]) << 8) | 255u;
#else
    const unsigned level = brightness < 15 ? brightness : 15;
    auto channel = [level](unsigned bits) {
        bits &= 31;
        return ((bits * 8 + bits / 4) * level) / 15;
    };
    return (channel(word) << 24) | (channel(word >> 5) << 16) | (channel(word >> 10) << 8) | 255u;
#endif
}

// Convert a range of CGRAM once per palette change, for use by tileFromPalette.
// Keep color zero opaque here. Transparency is local to each tile palette.
constexpr bool paletteRGBA8(std::span<std::uint32_t> out, std::span<const std::uint16_t> cgram,
                            unsigned brightness = 15) noexcept {
    if (cgram.empty() || cgram.size() > 256 || out.size() < cgram.size()) {
        return false;
    }
    for (unsigned i = 0; i < cgram.size(); ++i) {
        out[i] = bgr555(cgram[i], brightness);
    }
    return true;
}

namespace tile_detail {
constexpr bool depth(unsigned bits) noexcept {
    return bits == 2 || bits == 4 || bits == 8;
}

// Spread four bits into four independent byte lanes. Plane pairs occupy
// 16 bytes each. A row consumes two consecutive bytes of each pair.
constexpr std::uint32_t spread[16]{
    0x00000000, 0x01000000, 0x00010000, 0x01010000, 0x00000100, 0x01000100, 0x00010100, 0x01010100,
    0x00000001, 0x01000001, 0x00010001, 0x01010001, 0x00000101, 0x01000101, 0x00010101, 0x01010101,
};

template <unsigned Bits, class Pixel, class Color>
constexpr void expand(Pixel* dest, const std::uint8_t* planes, bool flipX, bool flipY,
                      Color color) noexcept {
    const unsigned mirror = (flipX ? 0x15u : 0u) | (flipY ? 0x2au : 0u);
    for (unsigned y = 0; y < 8; ++y) {
        std::uint32_t left = 0, right = 0;
        for (unsigned p = 0; p < Bits; ++p) {
            const unsigned row = planes[16 * (p / 2) + 2 * y + (p & 1)];
            left |= spread[row >> 4] << p;
            right |= spread[row & 15] << p;
        }
        for (unsigned x = 0; x < 4; ++x) {
            const unsigned slot = native::texelIndex(x, y, 8) ^ mirror;
            dest[slot] = color(left & 255);
            dest[slot ^ 16u] = color(right & 255);
            left >>= 8;
            right >>= 8;
        }
    }
}

template <class Pixel, class Color>
constexpr bool tile(std::span<Pixel> out, std::span<const std::uint8_t> planes, unsigned bpp,
                    std::size_t colors, unsigned base, bool flipX, bool flipY, Color color) noexcept {
    if (!depth(bpp) || planes.size() < 8 * bpp || out.size() < 64 || base > 255 ||
        base + (1u << bpp) > 256 || base + (1u << bpp) > colors) {
        return false;
    }
    if (bpp == 2) {
        expand<2>(out.data(), planes.data(), flipX, flipY, color);
    } else if (bpp == 4) {
        expand<4>(out.data(), planes.data(), flipX, flipY, color);
    } else {
        expand<8>(out.data(), planes.data(), flipX, flipY, color);
    }
    return true;
}
} // namespace tile_detail

// Expand one 8x8 character into a contiguous 64-texel Morton block. In an
// atlas, pass out.subspan(native::texelIndex(tileX * 8, tileY * 8, width)).
// A palette must contain the full bank starting at base. Index zero in
// that bank is transparent unless transparentZero is false.
// Invalid inputs leave the output unchanged. Clean the texture cache range
// before handing it to the GPU and wait for the fence before rewriting it.
constexpr bool tileFromPalette(std::span<std::uint32_t> out, std::span<const std::uint8_t> planes,
                               unsigned bpp, std::span<const std::uint32_t> rgba, unsigned base = 0,
                               bool flipX = false, bool flipY = false,
                               bool transparentZero = true) noexcept {
    return tile_detail::tile(out, planes, bpp, rgba.size(), base, flipX, flipY,
                             [&](unsigned i) { return i || !transparentZero ? rgba[base + i] : 0u; });
}

constexpr bool tileRGBA8(std::span<std::uint32_t> out, std::span<const std::uint8_t> planes,
                         unsigned bpp, std::span<const std::uint16_t> cgram, unsigned base = 0,
                         unsigned brightness = 15, bool flipX = false, bool flipY = false,
                         bool transparentZero = true) noexcept {
    return tile_detail::tile(out, planes, bpp, cgram.size(), base, flipX, flipY, [&](unsigned i) {
        return i || !transparentZero ? bgr555(cgram[base + i], brightness) : 0u;
    });
}

// Half-size texture for use with the native RGBA5551 sampler and binary alpha.
constexpr bool tileRGBA5551(std::span<std::uint16_t> out, std::span<const std::uint8_t> planes,
                            unsigned bpp, std::span<const std::uint16_t> cgram, unsigned base = 0,
                            unsigned brightness = 15, bool flipX = false, bool flipY = false,
                            bool transparentZero = true) noexcept {
    return tile_detail::tile(out, planes, bpp, cgram.size(), base, flipX, flipY, [&](unsigned i) {
        if (transparentZero && !i) {
            return std::uint16_t{};
        }
        const auto c = bgr555(cgram[base + i], brightness);
        return std::uint16_t(((c >> 16) & 0xf800) | ((c >> 13) & 0x7c0) | ((c >> 10) & 0x3e) | 1);
    });
}

struct MapCell {
    unsigned character, palette;
    bool highPriority, flipX, flipY;
};

constexpr MapCell mapCell(std::uint16_t word) noexcept {
    return {word & 1023u, (word >> 10) & 7u, bool(word & 0x2000), bool(word & 0x4000),
            bool(word & 0x8000)};
}

// x and y are tile coordinates. size contains BGnSC bits 0 and 1. Return
// the word offset from the screen base with wrapping, including negative scroll.
constexpr unsigned mapOffset(int x, int y, unsigned size) noexcept {
    const unsigned col = unsigned(x) & (size & 1 ? 63u : 31u);
    const unsigned row = unsigned(y) & (size & 2 ? 63u : 31u);
    const unsigned page = col / 32 + (row / 32) * (1 + (size & 1u));
    return 1024 * page + (row % 32) * 32 + col % 32;
}

// Split a 16x16 cell into four 8x8 characters. Select a destination quadrant
// first, then apply the returned cell's flips while expanding its pixels.
constexpr MapCell quadrant(MapCell cell, bool right, bool bottom) noexcept {
    const unsigned advance = (right != cell.flipX ? 1u : 0u) + (bottom != cell.flipY ? 16u : 0u);
    cell.character = (cell.character + advance) & 1023;
    return cell;
}

struct Object {
    int x;      // Signed 9-bit coordinate.
    unsigned y; // Wrapped 8-bit coordinate. Check both y and y - 256 when clipping.
    unsigned character, palette, priority;
    bool large, flipX, flipY;
    constexpr unsigned paletteBase() const noexcept { return 128 + palette * 16; }
};

// Decode the two OAM tables, including packed high bits. The game owns
// visibility rules and object dimensions. Paint equal-priority objects in
// descending OAM order so the lower index wins.
constexpr bool readObject(Object& out, std::span<const std::uint8_t> oam, unsigned index) noexcept {
    if (oam.size() < 544 || index >= 128) {
        return false;
    }
    const unsigned high = oam[512 + index / 4] >> (2 * (index % 4));
    const auto* p = oam.data() + index * 4;
    const unsigned attr = p[3];
    out = {int(p[0]) - int(high & 1) * 256,
           p[1],
           p[2] | ((attr & 1) << 8),
           (attr >> 1) & 7,
           (attr >> 4) & 3,
           bool(high & 2),
           bool(attr & 64),
           bool(attr & 128)};
    return true;
}

// Six square size pairs used by the port. Its two remaining selector
// values fall back to the last square pair.
constexpr unsigned objectSize(Object obj, std::uint8_t obsel) {
    constexpr unsigned small[]{8, 8, 8, 16, 16, 32, 32, 32};
    constexpr unsigned large[]{16, 32, 64, 32, 64, 64, 64, 64};
    return (obj.large ? large : small)[obsel >> 5];
}

// VRAM byte address of an OBJ's first 4 bpp character. OBSEL encodes
// the base and the gap to the second name table in units of VRAM words.
constexpr unsigned objectAddress(Object obj, std::uint8_t obsel) noexcept {
    const unsigned gap = (obj.character & 256) ? (1 + ((obsel >> 3) & 3)) * 8192 : 0;
    return ((obsel & 7) * 16384 + gap + (obj.character & 255) * 32) & 65535;
}
} // namespace citrogx::snes
