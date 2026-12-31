// SPDX-License-Identifier: MIT
// Precompute GX-style raster settings for a near=1, far=0 PICA200 target.
#ifndef CITROGX_GX_RASTER_HPP
#define CITROGX_GX_RASTER_HPP
#include <citrogx/native_format.h>

namespace citrogx::gx {
struct RasterState {
    std::uint8_t cull{}, blendMode{}, sourceFactor{}, destinationFactor{}, logic{};
    std::uint8_t writeColor{1}, writeAlpha{}, depthEnabled{}, depthTest{7}, writeDepth{};
    std::uint8_t pixelFormat{};
    std::uint8_t test0{7}, ref0{}, combine{}, test1{7}, ref1{};
    constexpr bool operator==(const RasterState&) const = default;
};

// A single PICA alpha test cannot express every pair of GX comparisons.
// FirstOnly and Compatibility are lossy. Check the result before submission.
enum class AlphaRoute : std::uint8_t { Single, FirstOnly, Compatibility };

namespace detail {
struct RasterTables {
    struct Test {
        std::uint8_t word, reference;
        AlphaRoute route;
    };
    std::uint16_t depth[2][2][2][2][8]{};
    std::uint8_t cull[256]{};
    Test alpha[4][8][8]{};
    std::uint32_t blend[2][8][8]{};
    std::uint32_t operation[4]{}, fixedBlend[4]{};
    std::uint8_t logic[4][16]{};

    consteval RasterTables() {
        using namespace native;
        constexpr Compare z[]{Compare::Never,        Compare::Greater, Compare::Equal,
                              Compare::GreaterEqual, Compare::Less,    Compare::NotEqual,
                              Compare::LessEqual,    Compare::Always};
        for (unsigned enabled = 0; enabled < 2; ++enabled) {
            for (unsigned write = 0; write < 2; ++write) {
                for (unsigned rgb = 0; rgb < 2; ++rgb) {
                    for (unsigned a = 0; a < 2; ++a) {
                        const unsigned mask = (rgb ? kWriteColor | kWriteAlpha : 0u) |
                                              (a ? kWriteAlpha : 0u) |
                                              (enabled && write ? kWriteDepth : 0u);
                        for (unsigned f = 0; f < 8; ++f) {
                            depth[enabled][write][rgb][a][f] =
                                enabled ? depthWord(z[f], mask)
                                        : depthWord(Compare::Always, mask) & ~1u;
                        }
                    }
                }
            }
        }
        // Cull::Both is handled by the caller before submission.
        cull[1] = std::uint8_t(Cull::Front);
        cull[2] = std::uint8_t(Cull::Back);

        constexpr Compare tests[]{Compare::Never,        Compare::Less,    Compare::Equal,
                                  Compare::LessEqual,    Compare::Greater, Compare::NotEqual,
                                  Compare::GreaterEqual, Compare::Always};
        for (unsigned op = 0; op < 4; ++op) {
            for (unsigned a = 0; a < 8; ++a) {
                for (unsigned b = 0; b < 8; ++b) {
                    auto& test = alpha[op][a][b];
                    const bool either = op == 1;
                    if (a == 7 && b == 7) {
                        test = {std::uint8_t(alphaWord(Compare::Always, 0)), 0,
                                op == 2 ? AlphaRoute::Compatibility : AlphaRoute::Single};
                        continue;
                    }
                    // Prefer the first reference when both shortcuts apply.
                    const bool first = b == 7 || (either && b == 0);
                    const bool second = a == 7 || (either && a == 0);
                    const std::uint8_t ref = !first && second ? 2 : 1;
                    const auto cmp = tests[ref == 1 ? a : b];
                    const bool approximate =
                        op == 2 || (either && (a == 7 || b == 7) && cmp != Compare::Always);
                    const auto route = !first && !second ? AlphaRoute::FirstOnly
                                       : approximate     ? AlphaRoute::Compatibility
                                                         : AlphaRoute::Single;
                    test = {std::uint8_t(alphaWord(cmp, 0) | 1u), ref, route};
                }
            }
        }
        using F = Factor;
        for (unsigned hasAlpha = 0; hasAlpha < 2; ++hasAlpha) {
            const F da = hasAlpha ? F::DestinationAlpha : F::One;
            const F inverse = hasAlpha ? F::OneMinusDestinationAlpha : F::Zero;
            const F src[]{F::Zero,
                          F::One,
                          F::Destination,
                          F::OneMinusDestination,
                          F::SourceAlpha,
                          F::OneMinusSourceAlpha,
                          da,
                          inverse};
            const F dst[]{
                F::Zero, F::One, F::Source, F::OneMinusSource, F::SourceAlpha, F::OneMinusSourceAlpha,
                da,      inverse};
            for (unsigned s = 0; s < 8; ++s) {
                for (unsigned d = 0; d < 8; ++d) {
                    blend[hasAlpha][s][d] = blendWord(src[s], dst[d]);
                }
            }
        }
        for (auto& op : operation) {
            op = kBlending;
        }
        operation[2] &= ~0x100u;
        fixedBlend[0] = kNoBlend;
        constexpr unsigned reverseSubtract = 2;
        fixedBlend[3] = blendWord(F::One, F::One) | reverseSubtract | (reverseSubtract << 8);
        // GX logic order: clear, AND, reverse AND, copy, inverted AND,
        // no-op, XOR, OR, NOR, equivalence, invert, reverse OR,
        // inverted copy, inverted OR, NAND, set.
        constexpr std::uint8_t codes[]{0, 1, 2, 3, 13, 6, 11, 9, 10, 12, 7, 14, 5, 15, 8, 4};
        for (unsigned i = 0; i < 16; ++i) {
            logic[2][i] = codes[i];
        }
    }
};
inline constexpr RasterTables raster{};
} // namespace detail

// Always updates the state. Logic operations select LOGIC_OP and leave the
// inactive BLEND_FUNC unchanged. The return value describes the alpha test.
[[nodiscard]] constexpr AlphaRoute bindRaster(native::PixelState& out, const RasterState& s) {
    const auto& table = detail::raster;
    out.depth =
        table.depth[!!s.depthEnabled][!!s.writeDepth][!!s.writeColor][!!s.writeAlpha][s.depthTest & 7];
    out.cull = table.cull[s.cull];
    const auto& alpha = table.alpha[s.combine < 4 ? s.combine : 0][s.test0 & 7][s.test1 & 7];
    const std::uint8_t references[]{0, s.ref0, s.ref1};
    out.alphaTest = alpha.word | (std::uint32_t(references[alpha.reference]) << 8);
    const unsigned mode = s.blendMode < 4 ? s.blendMode : 0;
    out.operation = table.operation[mode];
    out.logic = table.logic[mode][s.logic & 15];
    if (mode == 1) {
        out.blend = table.blend[s.pixelFormat == 1][s.sourceFactor < 7 ? s.sourceFactor : 7]
                               [s.destinationFactor < 7 ? s.destinationFactor : 7];
    } else if (mode != 2) {
        out.blend = table.fixedBlend[mode];
    }
    return alpha.route;
}
} // namespace citrogx::gx
#endif
