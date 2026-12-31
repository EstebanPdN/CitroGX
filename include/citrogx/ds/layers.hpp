// Stateless 2D layout, sampling and layer operations for Nintendo DS ports.
// Offsets are in bytes. The caller owns and bounds the source and destination.
#ifndef CITROGX_DS_LAYERS_HPP
#define CITROGX_DS_LAYERS_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace citrogx::ds {

// Text screens use 32 x 32 blocks. Extended affine screens use linear rows.
// Width and coordinates are in tiles, before reflection within each tile.
constexpr std::size_t textEntryOffset(unsigned width, unsigned x, unsigned y,
                                      bool extended = false) noexcept {
    if (extended) {
        return 2 * (std::size_t(y) * width + x);
    }
    const auto block = std::size_t(y / 32) * (width / 32) + x / 32;
    return block * 2048 + (y % 32) * 64 + (x % 32) * 2;
}

// Palette entries use the low 15 bits. Transparent index zero is a property
// of the tile, so the backdrop can still use palette entry zero.
constexpr std::uint32_t paletteArgb(std::uint16_t bgr555) noexcept {
    const auto channel = [](unsigned v) { return ((v & 31) << 3) | ((v & 31) >> 2); };
    return 0xff000000u | (channel(bgr555) << 16) | (channel(bgr555 >> 5) << 8) | channel(bgr555 >> 10);
}

constexpr unsigned tilePaletteBase(unsigned entry, bool eightBit, bool extended) noexcept {
    const unsigned bank = (entry >> 12) & 15;
    return eightBit ? (extended ? bank * 256 : 0) : bank * 16;
}

// x is the column in the unflipped tile after applying any X reflection.
constexpr unsigned paletteIndex(std::uint8_t packed, unsigned x, bool eightBit) noexcept {
    return eightBit ? packed : ((packed >> ((x & 1) * 4)) & 15);
}

struct ObjectTiles {
    unsigned tile;    // Low ten bits of attribute 2.
    unsigned columns; // Character width in tiles.
    bool eightBit;
    bool linear;       // 1D layout in DISPCNT.
    unsigned boundary; // 1D base address unit in bytes (32, 64, 128 or 256).

    constexpr unsigned tileBytes() const noexcept { return eightBit ? 64 : 32; }
    constexpr std::uint32_t row(unsigned tileY) const noexcept {
        const unsigned pitch = linear ? columns * tileBytes() : 1024;
        return tile * (linear ? boundary : 32) + tileY * pitch;
    }
    // Apply the engine's VRAM mask to this address before fetching the byte.
    constexpr std::uint32_t texel(unsigned x, unsigned y) const noexcept {
        const unsigned inTile = (y & 7) * 8 + (x & 7);
        return row(y / 8) + (x / 8) * tileBytes() + (eightBit ? inTile : inTile / 2);
    }
};

struct ObjectBounds {
    int x, y;
    unsigned width, height;         // On-screen box, possibly doubled.
    unsigned cellWidth, cellHeight; // Undoubled texture region.

    constexpr bool visible() const noexcept {
        return width && height && x < 256 && y < 192 && x + int(width) > 0 && y + int(height) > 0;
    }
};

// Shape 3 and disabled non-affine entries produce an empty box. A negative
// X uses nine-bit wrap. Y wraps above row zero for a box crossing row 256.
constexpr ObjectBounds objectBounds(unsigned attr0, unsigned attr1) noexcept {
    constexpr unsigned char dimensions[3][4][2] = {
        {{8, 8}, {16, 16}, {32, 32}, {64, 64}},
        {{16, 8}, {32, 8}, {32, 16}, {64, 32}},
        {{8, 16}, {8, 32}, {16, 32}, {32, 64}},
    };
    const unsigned shape = (attr0 >> 14) & 3, size = (attr1 >> 14) & 3;
    if (shape == 3 || (attr0 & 0x300) == 0x200) {
        return {};
    }
    const unsigned scale = (attr0 & 0x300) == 0x300 ? 2 : 1;
    const unsigned w = dimensions[shape][size][0], h = dimensions[shape][size][1];
    const int x = int(attr1 & 255) - int(attr1 & 256);
    const int y = int(attr0 & 255);
    // A doubled 64-line object is 128 lines tall, so it already wraps from Y = 129.
    const bool wrap = y + int(h * scale) > 256;
    return {x, wrap ? y - 256 : y, w * scale, h * scale, w, h};
}

// Strict back-to-front order. A smaller OAM index wins a priority tie.
// OBJ wins a tie with a BG at the same priority.
constexpr bool behindObject(unsigned priority, unsigned index, unsigned otherPriority,
                            unsigned otherIndex) noexcept {
    return priority > otherPriority || (priority == otherPriority && index > otherIndex);
}

constexpr bool behindBackground(unsigned objectPriority, unsigned bgPriority) noexcept {
    return objectPriority > bgPriority;
}

enum class OverlayPlacement { Above, Below, Separate };

// Decide whether all OBJ fit on one side of a precomposed overlay. Blending
// with the lower plane requires separate draws when an OBJ intervenes.
constexpr OverlayPlacement overlayPlacement(unsigned objMin, unsigned objMax, unsigned bgMin,
                                            unsigned bgMax, bool blended) noexcept {
    if (objMax <= bgMin) {
        return OverlayPlacement::Above;
    }
    if (objMin > bgMax && !blended) {
        return OverlayPlacement::Below;
    }
    return OverlayPlacement::Separate;
}

// A covered pixel sees the sprite instead of the intended rear BG. Use
// this condition to request a coverage mask for a translucent front BG.
constexpr bool blocksBlend(unsigned front, unsigned object, unsigned rear) noexcept {
    return object > front && object <= rear;
}

// Signed coefficients with eight fractional bits. A half-step bias keeps
// samples at exact integer boundaries inside the selected texel.
struct Affine2D {
    int xx = 256, xy = 0, yx = 0, yy = 256;

    // Normalized UV rows for a quad covering the 256 x 192 display. The
    // reference point is in 1/256 texels. Width and height are in texels.
    constexpr std::array<float, 6> backgroundUV(int x, int y, unsigned width,
                                                unsigned height) const noexcept {
        if (!width || !height) {
            return {};
        }
        const auto origin = [](int ref, int a, int b) {
            return float((double(ref) - 0.5 * (double(a) + b)) / 256 + 1.0 / 512);
        };
        return {float(xx) / width,  float(xy) * 0.75f / width,  origin(x, xx, xy) / width,
                float(yx) / height, float(yy) * 0.75f / height, origin(y, yx, yy) / height};
    }

    // Atlas texel rows. Evaluate at pixel centres relative to the box.
    constexpr std::array<double, 6> objectUV(unsigned boxWidth, unsigned boxHeight, unsigned cellWidth,
                                             unsigned cellHeight, unsigned u,
                                             unsigned v) const noexcept {
        const double x = boxWidth / 2 + 0.5, y = boxHeight / 2 + 0.5;
        return {xx / 256.0, xy / 256.0, u + cellWidth / 2.0 - (xx * x + xy * y) / 256 + 1.0 / 512,
                yx / 256.0, yy / 256.0, v + cellHeight / 2.0 - (yx * x + yy * y) / 256 + 1.0 / 512};
    }
};

constexpr unsigned weight8(unsigned coefficient) noexcept {
    return ((coefficient < 16 ? coefficient : 16) * 255 + 8) / 16;
}

struct LayerEffects {
    unsigned control;   // BLDCNT. Bits 0..5 select BG0..3, OBJ and backdrop.
    unsigned blend = 0; // BLDALPHA
    unsigned fade = 0;  // BLDY

    constexpr unsigned mode() const noexcept { return (control >> 6) & 3; }
    constexpr unsigned first() const noexcept { return control & 63; }
    constexpr unsigned second() const noexcept { return (control >> 8) & 63; }
    constexpr int level() const noexcept {
        const int step = int((fade & 31) < 16 ? (fade & 31) : 16);
        return mode() == 2 ? step : mode() == 3 ? -step : 0;
    }
    constexpr unsigned alpha() const noexcept { return weight8(blend & 31); }

    // Inputs are single layer bits. Opaque if the actual second layer is
    // not a target or the window suppresses effects. Two independent
    // weights need a separate blend pass instead of source-over alpha.
    static constexpr unsigned dualSource = 256;
    constexpr unsigned coverage(unsigned top, unsigned under, bool effects = true) const noexcept {
        if (!effects || mode() != 1 || !(first() & top) || !(second() & under)) {
            return 255;
        }
        const unsigned low = blend & 31, high = (blend >> 8) & 31;
        const unsigned a = low < 16 ? low : 16, b = high < 16 ? high : 16;
        return a + b == 16 ? alpha() : dualSource;
    }
};

// The LCD combiner rounds in eight-bit colour. DS brightness rounds in
// six-bit colour before expansion. Keep the two paths distinct.
constexpr unsigned gpuToneChannel(unsigned value, int level) noexcept {
    const int step = level < -16 ? -16 : level > 16 ? 16 : level;
    const unsigned alpha = weight8(unsigned(step < 0 ? -step : step));
    return ((step > 0 ? 255u : 0u) * alpha + (value & 255) * (255 - alpha) + 127) / 255;
}

constexpr unsigned dsToneChannel(unsigned value, int level) noexcept {
    const int step = level < -16 ? -16 : level > 16 ? 16 : level;
    const unsigned c = (value & 255) >> 2;
    const unsigned v =
        step > 0 ? c + ((63 - c) * unsigned(step) + 8) / 16 : c - (c * unsigned(-step) + 7) / 16;
    return step == 0 ? value & 255 : (v << 2) | (v >> 4);
}

} // namespace citrogx::ds
#endif
