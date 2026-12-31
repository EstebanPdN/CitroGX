#ifndef CITROGX_TEST_GX_STATE_CONTRACT_HPP
#define CITROGX_TEST_GX_STATE_CONTRACT_HPP

#include <citrogx/gx/material.hpp>
#include <citrogx/gx/raster.hpp>

namespace citrogx::test {
namespace gxStateChecks {
// Independent register encodings. Each source is three nibbles, in the
// order read by PICA. Test both halves, including unused input slots.
constexpr bool materials(unsigned unit, bool raster) {
    constexpr unsigned colors[]{0,          0x0f080a0f, 0x0f08000f, 0x0a08090f, 0x0008090f,
                                0x0a0c080f, 0x000c080f, 0x0f0f0f08, 0x0f0f0f0a, 0x0f0f0f00,
                                0x0f080c00, 0x0f080e02, 0x0f080e00, 0x01000e0f};
    constexpr unsigned alphas[]{0,          0x07040507, 0x07040007, 0x07070705, 0x07070700,
                                0x07070704, 0x07040601, 0x07040600, 0x04070700, 0x07070707};
    const unsigned t = unit == 3 ? 14 : 3 + unit, r = raster ? 0 : 14;
    const unsigned rgbSources[]{0xfff,
                                t + r * 0x110,
                                t + 0xff0,
                                t * 0x101 + r * 16,
                                t * 0x101 + 0xf0,
                                raster ? 14 + r * 16 + t * 256 : t * 0x111, // Zero mixed with white
                                0xfe + t * 256,
                                t * 0x111,
                                r * 0x111,
                                0xfff,
                                15 + t * 0x110,
                                t + 0xee0,
                                t + 0xfe0,
                                0xeff};
    const unsigned alphaSources[]{0xfff,     t + r * 0x110, t + 0xff0, r * 0x111,      0xfff,
                                  t * 0x111, t + 0xee0,     t + 0xfe0, 15 + t * 0x110, 0xeee};
    constexpr unsigned rgbOp[]{4, 1, 1, 4, 4, 4, 4, 0, 0, 0, 2, 8, 8, 4};
    constexpr unsigned alphaOp[]{4, 1, 1, 0, 0, 0, 8, 8, 2, 0};
    for (unsigned c = 0; c < 14; ++c) {
        for (unsigned a = 0; a < 10; ++a) {
            const auto key = gx::materialId(gx::color(colors[c]), gx::alpha(alphas[a]));
            if (key != (a << 4 | c)) {
                return false;
            }
            gx::MaterialStage got{};
            if (!gx::materialStage(got, key, unit, raster, 0x89563412u)) {
                return false;
            }
            const unsigned rgb = c >= 11 ? 0x563412u
                                 : ((c == 5 && raster) || c == 6 || c == 10) ? 0xffffffu : 0;
            const unsigned opacity = a == 6 || a == 7 ? 0x89000000u : 0;
            const unsigned operand = c == 3 || c == 4 ? 0x200u : c == 13 ? 0x20u : 0;
            const gx::MaterialStage expected{rgbSources[c] | (alphaSources[a] << 16), operand,
                                             (c == 5 && !raster ? 0 : rgbOp[c]) | (alphaOp[a] << 16),
                                             rgb | opacity,
                                             c == 12 ? 1u : 0u};
            if (got != expected) {
                return false;
            }
        }
    }
    return true;
}

constexpr bool rejectInvalid() {
    gx::MaterialStage out{1, 2, 3, 4, 5};
    const auto saved = out;
    if (gx::color(gx::tuple(1, 2, 3, 4)) != gx::Color::Unknown ||
        gx::alpha(gx::tuple(2, 3, 4, 5)) != gx::Alpha::Unknown) {
        return false;
    }
    for (unsigned id = 0; id < 256; ++id) {
        const bool valid = (id & 15) < 14 && id < 160;
        if (gx::knownMaterial(uint8_t(id)) != valid) {
            return false;
        }
        if (!valid && (gx::materialStage(out, uint8_t(id), 0, true) || out != saved)) {
            return false;
        }
    }
    return !gx::materialStage(out, 0, 4, true) && out == saved;
}

constexpr bool depthAndCull() {
    constexpr unsigned reverse[]{0, 6, 2, 7, 4, 3, 5, 1};
    gx::RasterState s;
    native::PixelState p{};
    for (unsigned i = 0; i < 128; ++i) {
        s.depthEnabled = (i >> 6) & 1;
        s.writeDepth = (i >> 5) & 1;
        s.writeColor = (i >> 4) & 1;
        s.writeAlpha = (i >> 3) & 1;
        s.depthTest = i & 7;
        const unsigned value = s.depthEnabled ? (1u | (reverse[i & 7] << 4)) : 0x10u;
        const unsigned writes = (s.writeColor   ? 0xf00u
                                 : s.writeAlpha ? 0x800u
                                                : 0) |
                                (s.depthEnabled && s.writeDepth ? 0x1000u : 0);
        if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.depth != (value | writes)) {
            return false;
        }
    }
    for (unsigned i = 0; i < 256; ++i) {
        s.cull = uint8_t(i);
        if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.cull != (i == 1   ? 2u
                                                                         : i == 2 ? 1u
                                                                                  : 0u)) {
            return false;
        }
    }
    return true;
}

constexpr bool alphaTests() {
    constexpr unsigned compare[]{0, 4, 2, 5, 6, 3, 7, 1};
    gx::RasterState s;
    s.ref0 = 0x39;
    s.ref1 = 0x81;
    native::PixelState p{};
    for (unsigned i = 0; i < 256; ++i) {
        s.combine = i >> 6;
        s.test0 = (i >> 3) & 7;
        s.test1 = i & 7;
        const auto route = gx::bindRaster(p, s);
        const bool pass0 = s.test0 == 7, pass1 = s.test1 == 7;
        const bool first = pass1 || (s.combine == 1 && s.test1 == 0);
        const bool second = pass0 || (s.combine == 1 && s.test0 == 0);
        const unsigned code =
            first || !second ? 0x3901 | (compare[s.test0] << 4) : 0x8101 | (compare[s.test1] << 4);
        if (p.alphaTest != (pass0 && pass1 ? 0x10 : code)) {
            return false;
        }
        if ((route == gx::AlphaRoute::FirstOnly) != (!first && !second)) {
            return false;
        }
    }
    s.test0 = 7;
    s.test1 = 0;
    s.combine = 1;
    if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.alphaTest != 0x3911) {
        return false;
    }
    s.test1 = 3;
    return gx::bindRaster(p, s) == gx::AlphaRoute::Compatibility && p.alphaTest == 0x8151;
}

constexpr bool blendAndLogic() {
    constexpr unsigned source[2][8]{{0, 1, 4, 5, 6, 7, 1, 0}, {0, 1, 4, 5, 6, 7, 8, 9}};
    constexpr unsigned destination[2][8]{{0, 1, 2, 3, 6, 7, 1, 0}, {0, 1, 2, 3, 6, 7, 8, 9}};
    constexpr unsigned logic[]{0, 1, 2, 3, 13, 6, 11, 9, 10, 12, 7, 14, 5, 15, 8, 4};
    gx::RasterState s;
    native::PixelState p{};
    for (unsigned i = 0; i < 128; ++i) {
        s.pixelFormat = i >> 6;
        s.sourceFactor = (i >> 3) & 7;
        s.destinationFactor = i & 7;
        s.blendMode = 1;
        const unsigned factors = source[s.pixelFormat][s.sourceFactor] |
                                 (destination[s.pixelFormat][s.destinationFactor] << 4);
        if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.blend != factors * 0x01010000u ||
            p.operation != 0xe40100 || p.logic) {
            return false;
        }
    }
    s.blendMode = 3;
    if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.blend != 0x11110202) {
        return false;
    }
    s.blendMode = 2;
    for (unsigned i = 0; i < 16; ++i) {
        s.logic = uint8_t(i);
        if (gx::bindRaster(p, s) != gx::AlphaRoute::Single || p.blend != 0x11110202 ||
            p.operation != 0xe40000 || p.logic != logic[i]) {
            return false;
        }
    }
    s.blendMode = 0;
    return gx::bindRaster(p, s) == gx::AlphaRoute::Single && p.blend == 0x01010000 &&
           p.operation == 0xe40100 && !p.logic;
}
} // namespace gxStateChecks

inline constexpr bool gxStateContract() {
    using namespace gxStateChecks;
    for (unsigned unit = 0; unit < 4; ++unit) {
        if (!materials(unit, false) || !materials(unit, true)) {
            return false;
        }
    }
    return rejectInvalid() && depthAndCull() && alphaTests() && blendAndLogic();
}
static_assert(gxStateContract());
} // namespace citrogx::test

#endif
