// Direct PICA200 state for a rotated DS render pass. All coordinates
// below refer to the physical framebuffer. Addresses are physical bytes.
#ifndef CITROGX_DS_RASTER_HPP
#define CITROGX_DS_RASTER_HPP
#include "../commands.hpp"
#include <algorithm>
#include <array>
#include <cmath>

namespace citrogx::ds::raster {
enum class Color { Rgba8, Rgb8 };
struct Frame {
    u32 color, depth; // Pass depth = 0 for a color-only target.
    unsigned width, height;
    Color format;
};
struct Area {
    unsigned x, y, width, height;
};

inline bool target(Words& out, const Frame& fb, Area box, bool flushPrevious) {
    if (!fb.color || ((fb.color | fb.depth) & 7) || !fb.width || !fb.height || fb.width > 1024 ||
        fb.height > 1024 || !box.width || !box.height || box.width > fb.width ||
        box.height > fb.height || box.x > fb.width - box.width || box.y > fb.height - box.height ||
        (fb.format != Color::Rgba8 && fb.format != Color::Rgb8) || !out.room(flushPrevious ? 32 : 30)) {
        return false;
    }
    if (flushPrevious) {
        out.one(reg::PictureFlush, 1);
    }
    out.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000u | ((fb.height - 1) << 12) | fb.width;
    const u32 place[]{fb.depth >> 3, fb.color >> 3, size};
    out.run(reg::DepthPlace, place, 3);
    out.one(reg::RenderSize, size);
    out.one(reg::DepthFormat, fb.depth ? 3 : 0);
    out.one(reg::ColorFormat, fb.format == Color::Rgb8 ? 0x10001 : 2);
    out.one(reg::PictureBlock32, 0);
    const u32 access = fb.depth ? 3 : 0, mask[]{15, 15, access, access};
    out.run(reg::ColorRead, mask, 4);
    const u32 viewport[]{float24(box.width * .5f), float31(2.f / box.width) << 1,
                         float24(box.height * .5f), float31(2.f / box.height) << 1};
    out.run(reg::ViewportWidth, viewport, 4);
    out.one(reg::ViewportPlace, (box.y << 16) | box.x);
    out.one(reg::ScissorMode, 0);
    return true;
}

// PICA scissors use inclusive ends. The public rectangle is half-open.
inline bool scissor(Words& out, unsigned mode, unsigned left, unsigned low, unsigned right,
                    unsigned high) {
    if (mode == 0) {
        if (!out.room(2)) {
            return false;
        }
        out.one(reg::ScissorMode, 0);
        return true;
    }
    if ((mode != 1 && mode != 3) || left >= right || low >= high || right > 1024 || high > 1024 ||
        !out.room(4)) {
        return false;
    }
    const u32 values[]{mode, left | (low << 16), (right - 1) | ((high - 1) << 16)};
    out.run(reg::ScissorMode, values, 3);
    return true;
}

inline bool sampler(Words& out, unsigned unit, u32 address, unsigned width, unsigned height, u32 format,
                    u32 params, u32 border = 0) {
    constexpr auto extent = [](unsigned n) { return n >= 8 && n <= 1024 && !(n & (n - 1)); };
    if (unit >= 3 || !address || (address & 7) || !extent(width) || !extent(height) || format > 13 ||
        !out.room(8)) {
        return false;
    }
    const u32 values[]{border, (width << 16) | height, params, 0, address >> 3};
    out.run(reg::kUnitBorder[unit], values, 5);
    out.one(reg::kUnitType[unit], format);
    return true;
}

// Inputs in order: float3 position, float2 UV, ubyte4 color, optional
// short4 normal, optional ubyte4 palette rows. Use one contiguous stream.
inline bool attributes(Words& out, unsigned count) {
    constexpr auto layout = [](unsigned n, u32 packed, u32 mask) {
        return std::array<u32, 12>{packed,
                                   commandHead(reg::VertexFormatLow, 15, 1, true),
                                   mask,
                                   0,
                                   0xa0000000u | (n - 1),
                                   commandHead(reg::VertexInput, 11, 0, false),
                                   n - 1,
                                   commandHead(reg::AttributeCount, 15, 0, false),
                                   n == 5   ? 0x43210u
                                   : n == 4 ? 0x3210u
                                            : 0x210u,
                                   commandHead(reg::VertexPermutation, 15, 1, true),
                                   0,
                                   0};
    };
    static constexpr auto layouts = std::array{
        layout(3, 0xd7b, 0x2ff80000), layout(4, 0xed7b, 0x3ff00000), layout(5, 0xded7b, 0x4fe00000)};
    if (count < 3 || count > 5 || !out.room(12)) {
        return false;
    }
    const auto& packet = layouts[count - 3];
    out.copy(packet.data(), packet.size());
    return true;
}

// Pass 128 initial visibility values and 128 signed changes as generated
// by FogRamp::lookup. Validate the entire table before modifying the list.
inline bool fogTable(Words& out, const float* table, u32 color) {
    if (!table || !out.room(134)) {
        return false;
    }
    u32 lut[128];
    for (unsigned i = 0; i < 128; ++i) {
        if (!std::isfinite(table[i]) || !std::isfinite(table[i + 128])) {
            return false;
        }
        const unsigned base = std::min(unsigned(std::clamp(table[i], 0.f, 1.f) * 2048.f), 2047u);
        const int diff = std::min(int(std::clamp(table[i + 128], -2.f, 2.f) * 2048.f), 4095);
        lut[i] = (base << 13) | (unsigned(diff) & 8191);
    }
    out.one(reg::FogColor, color);
    out.one(0xe6, 0);
    return out.repeat(0xe8, lut, 128);
}
} // namespace citrogx::ds::raster
#endif
