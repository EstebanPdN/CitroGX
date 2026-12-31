#pragma once

#include "citrogx/snes/tiles.hpp"
#include <array>

inline bool testSnesTiles() {
    using namespace citrogx::snes;
    if (bgr555(0x001f) != 0xff0000ff || bgr555(0x03e0) != 0x00ff00ff || bgr555(0xfc00) != 0x0000ffff ||
        bgr555(0xffff, 0) != 0xff || bgr555(0x7fff, 7) != 0x777777ff ||
        bgr555(0x7fff, 40) != 0xffffffff) {
        return false;
    }

    std::array<std::uint16_t, 256> cgram{};
    std::array<std::uint32_t, 256> rgba{};
    for (unsigned i = 0; i < 256; ++i) {
        cgram[i] = std::uint16_t((i & 31) | ((i >> 5) << 5) | (((255 - i) & 31) << 10));
    }
    if (!paletteRGBA8(rgba, cgram) || paletteRGBA8(std::span(rgba).first<255>(), cgram)) {
        return false;
    }
    std::array<std::uint32_t, 64> direct{}, cached{};
    std::array<std::uint16_t, 64> small{};
    std::array<std::uint8_t, 64> planes{};
    // Encode each plane independently, then check row order, all eight
    // bit weights, all four flip combinations and two PICA formats.
    for (unsigned bits : {2u, 4u, 8u}) {
        const unsigned base = 256 - (1u << bits);
        auto index = [bits](unsigned x, unsigned y) { return ((x + 8 * y) * 37) & ((1u << bits) - 1); };
        planes.fill(0);
        for (unsigned y = 0; y < 8; ++y) {
            for (unsigned x = 0; x < 8; ++x) {
                for (unsigned bit = 0; bit < bits; ++bit) {
                    if (index(x, y) & (1u << bit)) {
                        planes[bit / 2 * 16 + y * 2 + bit % 2] |= std::uint8_t(128 >> x);
                    }
                }
            }
        }
        auto input = std::span(planes).first(bits * 8);
        for (unsigned f = 0; f < 4; ++f) {
            const bool h = f & 1, v = f & 2;
            if (!tileRGBA8(direct, input, bits, cgram, base, 15, h, v) ||
                !tileFromPalette(cached, input, bits, rgba, base, h, v) ||
                !tileRGBA5551(small, input, bits, cgram, base, 15, h, v) || direct != cached) {
                return false;
            }
            for (unsigned y = 0; y < 8; ++y) {
                for (unsigned x = 0; x < 8; ++x) {
                    const unsigned code = index(h ? 7 - x : x, v ? 7 - y : y);
                    const unsigned at = citrogx::native::texelIndex(x, y, 8);
                    const unsigned src = cgram[base + code];
                    const unsigned packed =
                        (src & 31) << 11 | (src >> 5 & 31) << 6 | (src >> 10 & 31) << 1 | 1;
                    if (direct[at] != (code ? rgba[base + code] : 0u) ||
                        small[at] != (code ? packed : 0u)) {
                        return false;
                    }
                }
            }
        }
        if (!tileRGBA8(direct, input, bits, cgram, base, 15, false, false, false) ||
            direct[0] != rgba[base]) {
            return false;
        }
        cached = direct;
        if (tileRGBA8(direct, input.first(input.size() - 1), bits, cgram, base) ||
            tileRGBA8(direct, input, bits, cgram, base + 1) ||
            tileRGBA8(std::span(direct).first<63>(), input, bits, cgram, base) ||
            tileRGBA8(direct, input, 32, cgram, 0) || direct != cached) {
            return false;
        }
    }

    if (mapOffset(-1, -1, 0) != 1023 || mapOffset(32, 32, 1) != 1024 || mapOffset(32, 32, 2) != 1024 ||
        mapOffset(32, 32, 3) != 3072 || mapOffset(63, 63, 3) != 4095 || mapOffset(64, 64, 3) != 0) {
        return false;
    }
    const auto cell = mapCell(0xfbff);
    if (cell.character != 1023 || cell.palette != 6 || !cell.highPriority || !cell.flipX ||
        !cell.flipY || quadrant(cell, false, false).character != 16 ||
        quadrant(cell, true, true).character != 1023) {
        return false;
    }

    std::array<std::uint8_t, 544> oam{};
    oam[508] = 248;
    oam[509] = 250;
    oam[510] = 3;
    oam[511] = 0xeb;
    oam[543] = 0xc0;
    Object obj{};
    if (!readObject(obj, oam, 127) || obj.x != -8 || obj.y != 250 || !obj.large ||
        obj.character != 259 || obj.paletteBase() != 208 || obj.priority != 2 || !obj.flipX ||
        !obj.flipY || objectAddress(obj, 0x0b) != 96 || objectSize(obj, 0x00) != 16 ||
        objectSize(obj, 0xe0) != 64) {
        return false;
    }
    return !readObject(obj, oam, 128) && !readObject(obj, std::span(oam).first<543>(), 127) &&
           obj.x == -8;
}
