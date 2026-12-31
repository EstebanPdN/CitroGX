// Compile fixed PICA200 draw and material words once. Only the range of a
// draw and the values of changed registers vary during command submission.
#ifndef CITROGX_PACKETS_HPP
#define CITROGX_PACKETS_HPP

#include "ds.hpp"

#include <array>
#include <cstdint>

namespace citrogx {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s16 = std::int16_t;

namespace reg { // Names as in 3dbrew's "GPU/Internal Registers"
enum : unsigned {
    Finalize = 0x010,
    FaceCulling = 0x040,
    ViewportWidth = 0x041,
    ClipPlane = 0x047,
    DepthMapScale = 0x04D,
    EarlyDepthFunction = 0x061,
    EarlyDepthTest1 = 0x062,
    EarlyDepthClear = 0x063,
    ScissorMode = 0x065,
    ViewportPlace = 0x068,
    EarlyDepthData = 0x06A,
    DepthMapEnable = 0x06D,
    RenderSize = 0x06E,
    UnitConfig = 0x080,
    Unit0Shadow = 0x08B,
    LightingEnable0 = 0x08F,
    CombinerBuffer = 0x0E0,
    FogColor = 0x0E1,
    CombinerBufferColor = 0x0FD,
    ColorOperation = 0x100,
    BlendFunction = 0x101,
    LogicOperation = 0x102,
    BlendColor = 0x103,
    AlphaTest = 0x104,
    StencilTest = 0x105,
    StencilOperation = 0x106,
    DepthColorMask = 0x107,
    PictureInvalidate = 0x110,
    PictureFlush = 0x111,
    ColorRead = 0x112,
    DepthFormat = 0x116,
    ColorFormat = 0x117,
    EarlyDepthTest2 = 0x118,
    PictureBlock32 = 0x11B,
    DepthPlace = 0x11C,
    GasDepthFunction = 0x126,
    FragmentShadow = 0x130,
    LightingEnable1 = 0x1C6,
    VertexBase = 0x200,
    VertexFormatLow = 0x201,
    VertexBuffer0 = 0x203,
    IndexBuffer = 0x227,
    VertexCount = 0x228,
    GeometryConfig = 0x229,
    FirstVertex = 0x22A,
    DrawArrays = 0x22E,
    DrawElements = 0x22F,
    VertexFunction = 0x231,
    FixedIndex = 0x232,
    FixedData = 0x233,
    AttributeCount = 0x242,
    StartDraw = 0x245,
    GeometryConfig2 = 0x253,
    PrimitiveConfig = 0x25E,
    PrimitiveRestart = 0x25F,
    Bools = 0x2B0,
    VertexInput = 0x2B9,
    VertexEntry = 0x2BA,
    VertexPermutation = 0x2BB,
    FloatIndex = 0x2C0,
    FloatData = 0x2C1,
};
// Each texture unit: border color, size, parameters, levels, address.
constexpr unsigned kUnitBorder[3]{0x081, 0x091, 0x099};
constexpr unsigned kUnitType[3]{0x08E, 0x096, 0x09E};
// Each stage: sources, operands, operation, constant, scale.
constexpr unsigned kStage[6]{0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0, 0x0F8};
} // namespace reg

constexpr u32 commandHead(unsigned reg, unsigned mask, unsigned further, bool nextRegisters) {
    return (nextRegisters ? 0x80000000u : 0u) | further << 20 | mask << 16 | reg;
}

namespace packets {

// These low-level writes require two or four reserved output words.
// Keep the register and mask fixed at the call site.
template <unsigned Register, unsigned Mask = 15> constexpr void masked(u32* dst, u32 value) noexcept {
    static_assert(Register < 0x300 && Mask <= 15);
    constexpr u32 header = commandHead(Register, Mask, 0, false);
    dst[0] = value;
    dst[1] = header;
}

constexpr void buffer0(u32* dst, u32 offset, u32 low, u32 high) noexcept {
    dst[0] = offset;
    dst[1] = commandHead(reg::VertexBuffer0, 15, 2, true);
    dst[2] = low;
    dst[3] = high;
}

// Each stage holds the five consecutive TEV register values in hardware
// order: sources, operands, functions, constant and scale.
using Stage = std::array<u32, 5>;

namespace detail {
constexpr u32 head(unsigned r, unsigned mask = 15) {
    return commandHead(r, mask, 0, false);
}
constexpr std::array<u32, 30> indexed(bool strip) {
    const u32 geometry = strip ? 0u : 0x100u;
    return {{
        strip ? 0x100u : 0x300u,
        head(reg::PrimitiveConfig, 2),
        1,
        head(reg::PrimitiveRestart),
        0,
        head(reg::IndexBuffer),
        0,
        head(reg::VertexCount),
        0,
        head(reg::FirstVertex),
        geometry,
        head(reg::GeometryConfig, 2),
        geometry,
        head(reg::GeometryConfig2, 2),
        0,
        head(reg::StartDraw, 1),
        1,
        head(reg::DrawElements),
        1,
        head(reg::StartDraw, 1),
        0,
        head(reg::GeometryConfig, 2),
        0,
        head(reg::GeometryConfig2, 2),
        1,
        head(reg::VertexFunction),
        0,
        head(reg::PrimitiveConfig, 8),
        0,
        head(reg::PrimitiveConfig, 8),
    }};
}
constexpr std::array<u32, 22> arrays(u32 primitive) {
    return {{
        primitive,   head(reg::PrimitiveConfig, 2), 1, head(reg::PrimitiveRestart),
        0x80000000u, head(reg::IndexBuffer),        0, head(reg::VertexCount),
        0,           head(reg::FirstVertex),        1, head(reg::GeometryConfig2, 1),
        0,           head(reg::StartDraw, 1),       1, head(reg::DrawArrays),
        1,           head(reg::StartDraw, 1),       0, head(reg::GeometryConfig2, 1),
        1,           head(reg::VertexFunction),
    }};
}
constexpr auto tones() {
    std::array<Stage, 33> table{};
    for (int i = -16; i <= 16; ++i) {
        // Interpolate constant and previous RGB using the constant alpha.
        // Alpha always passes through. At level zero both channels pass.
        table[i + 16] = i ? Stage{0x000f0efe, 0x200, 4, ds::brightness(i), 0}
                          : Stage{0x000f000f, 0, 0, 0xffffffff, 0};
    }
    return table;
}
} // namespace detail

// These are templates only. Words::indexed replaces words 4 and 6 with
// index configuration and count. Words::arrays sets 6 and 8 to count and
// first vertex. Never submit a zero-count template directly.
inline constexpr std::array<u32, 30> kIndexed[]{detail::indexed(false), detail::indexed(true)};
inline constexpr std::array<u32, 22> kArrays[]{detail::arrays(0), detail::arrays(0x100),
                                               detail::arrays(0x200)};

// Multiply primary color by texture 0 independently for RGB and alpha.
// For a glyph with an A4 mask, leave RGB alone and select alpha only.
inline constexpr Stage kTexture[]{
    {0, 0, 0, 0xffffffff, 0},
    {3, 0, 1, 0xffffffff, 0},
    {0x30000, 0, 0x10000, 0xffffffff, 0},
    {0x30003, 0, 0x10001, 0xffffffff, 0},
};
constexpr const Stage& texture(bool sampleRgb, bool sampleAlpha) noexcept {
    return kTexture[unsigned(sampleRgb) | (unsigned(sampleAlpha) << 1)];
}

inline constexpr auto kTone = detail::tones();
constexpr const Stage& tone(int level) noexcept {
    return kTone[level < -16 ? 0 : level > 16 ? 32 : level + 16];
}

} // namespace packets
} // namespace citrogx
#endif
