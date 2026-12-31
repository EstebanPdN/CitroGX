// SPDX-License-Identifier: MIT
// Compact identifiers for common GX texture combiner inputs. The producer
// only needs C++17 and stdint.h. The C++20 consumer owns the PICA200 bank.
#ifndef CITROGX_GX_MATERIAL_HPP
#define CITROGX_GX_MATERIAL_HPP

#include <stdint.h>

namespace citrogx::gx {
enum class Color : uint8_t {
    Initial,
    TextureRaster,
    TexturePrevious,
    DecalRaster,
    DecalPrevious,
    RasterToWhite,
    PreviousToWhite,
    Texture,
    Raster,
    Previous,
    AddTexture,
    TextureScaleBias,
    DoubleTextureScaleAdd,
    MixPreviousAlpha,
    Count,
    Unknown = 15
};
enum class Alpha : uint8_t {
    Initial,
    TextureRaster,
    TexturePrevious,
    Raster,
    Previous,
    Texture,
    TextureScaleBias,
    TextureScaleAdd,
    AddTexture,
    Zero,
    Count,
    Unknown = 15
};

constexpr unsigned tuple(uint8_t a, uint8_t b, uint8_t c, uint8_t d) {
    return (unsigned(a) << 24) | (unsigned(b) << 16) | (unsigned(c) << 8) | d;
}

constexpr Color color(unsigned inputs) {
    switch (inputs) {
    case 0:
        return Color::Initial;
    case tuple(15, 8, 10, 15):
        return Color::TextureRaster;
    case tuple(15, 8, 0, 15):
        return Color::TexturePrevious;
    case tuple(10, 8, 9, 15):
        return Color::DecalRaster;
    case tuple(0, 8, 9, 15):
        return Color::DecalPrevious;
    case tuple(10, 12, 8, 15):
        return Color::RasterToWhite;
    case tuple(0, 12, 8, 15):
        return Color::PreviousToWhite;
    case tuple(15, 15, 15, 8):
        return Color::Texture;
    case tuple(15, 15, 15, 10):
        return Color::Raster;
    case tuple(15, 15, 15, 0):
        return Color::Previous;
    case tuple(15, 8, 12, 0):
        return Color::AddTexture;
    case tuple(15, 8, 14, 2):
        return Color::TextureScaleBias;
    case tuple(15, 8, 14, 0):
        return Color::DoubleTextureScaleAdd;
    case tuple(1, 0, 14, 15):
        return Color::MixPreviousAlpha;
    default:
        return Color::Unknown;
    }
}

constexpr Alpha alpha(unsigned inputs) {
    switch (inputs) {
    case 0:
        return Alpha::Initial;
    case tuple(7, 4, 5, 7):
        return Alpha::TextureRaster;
    case tuple(7, 4, 0, 7):
        return Alpha::TexturePrevious;
    case tuple(7, 7, 7, 5):
        return Alpha::Raster;
    case tuple(7, 7, 7, 0):
        return Alpha::Previous;
    case tuple(7, 7, 7, 4):
        return Alpha::Texture;
    case tuple(7, 4, 6, 1):
        return Alpha::TextureScaleBias;
    case tuple(7, 4, 6, 0):
        return Alpha::TextureScaleAdd;
    case tuple(4, 7, 7, 0):
        return Alpha::AddTexture;
    case tuple(7, 7, 7, 7):
        return Alpha::Zero;
    default:
        return Alpha::Unknown;
    }
}

constexpr uint8_t materialId(Color rgb, Alpha a) {
    return uint8_t(unsigned(rgb) | (unsigned(a) << 4));
}
constexpr Color colorId(uint8_t id) {
    return Color(id & 15);
}
constexpr Alpha alphaId(uint8_t id) {
    return Alpha(id >> 4);
}
constexpr bool knownMaterial(uint8_t id) {
    return colorId(id) < Color::Count && alphaId(id) < Alpha::Count;
}
constexpr bool usesColorConstant(Color c) {
    return c == Color::TextureScaleBias || c == Color::DoubleTextureScaleAdd ||
           c == Color::MixPreviousAlpha;
}
constexpr bool usesAlphaConstant(Alpha a) {
    return a == Alpha::TextureScaleBias || a == Alpha::TextureScaleAdd;
}
} // namespace citrogx::gx

#if __cplusplus >= 202002L
#include <citrogx/hand.hpp>
#include <cstdlib>

namespace citrogx::gx {
// Register values in TEXENV order. A fixed channel reads this stage's
// constant. Select which channels of the constant to replace at bind time.
struct MaterialStage {
    uint32_t source, operand, combiner, color, scale;
    constexpr bool operator==(const MaterialStage&) const = default;
};

namespace detail {
consteval hand::Half colorHalf(Color c, hand::Arg tex, hand::Arg raster) {
    using namespace hand;
    switch (c) {
    case Color::Initial:
        return mix(Before, Before, Before);
    case Color::TextureRaster:
        return times(tex, raster);
    case Color::TexturePrevious:
        return times(tex, Before);
    case Color::DecalRaster:
        return mix(raster, tex, alphaOf(tex));
    case Color::DecalPrevious:
        return mix(Before, tex, alphaOf(tex));
    case Color::RasterToWhite:
        return mix(raster, Fixed, tex);
    case Color::PreviousToWhite:
        return mix(Before, Fixed, tex);
    case Color::Texture:
        return keep(tex);
    case Color::Raster:
        return keep(raster);
    case Color::Previous:
        return keep(Before);
    case Color::AddTexture:
        return add(Before, tex);
    case Color::TextureScaleBias:
        return timesAdd(tex, Fixed, Fixed);
    case Color::DoubleTextureScaleAdd:
        return doubled(timesAdd(tex, Fixed, Before));
    case Color::MixPreviousAlpha:
        return mix(alphaOf(Before), Before, Fixed);
    default:
        std::abort();
    }
}

consteval hand::Half alphaHalf(Alpha a, hand::Arg tex, hand::Arg raster) {
    using namespace hand;
    switch (a) {
    case Alpha::Initial:
        return mix(Before, Before, Before);
    case Alpha::TextureRaster:
        return times(tex, raster);
    case Alpha::TexturePrevious:
        return times(tex, Before);
    case Alpha::Raster:
        return keep(raster);
    case Alpha::Previous:
        return keep(Before);
    case Alpha::Texture:
        return keep(tex);
    case Alpha::TextureScaleBias:
        return timesAdd(tex, Fixed, Fixed);
    case Alpha::TextureScaleAdd:
        return timesAdd(tex, Fixed, Before);
    case Alpha::AddTexture:
        return add(Before, tex);
    case Alpha::Zero:
        return keep(Fixed);
    default:
        std::abort();
    }
}

// Evaluate one texture unit at a time to bound compiler constant evaluation.
struct UnitStages {
    MaterialStage values[2][unsigned(Color::Count)][unsigned(Alpha::Count)]{};
    consteval explicit UnitStages(hand::Arg tex) {
        for (unsigned r = 0; r < 2; ++r) {
            const auto channel = r ? hand::Raster : hand::Fixed;
            for (unsigned c = 0; c < unsigned(Color::Count); ++c) {
                // Without a vertex color the raster input is zero, so this mix gives the texture.
                const bool bare = !r && Color(c) == Color::RasterToWhite;
                const auto rgb = bare ? hand::keep(tex) : colorHalf(Color(c), tex, channel);
                const auto white = !bare && (Color(c) == Color::AddTexture || Color(c) == Color::RasterToWhite ||
                                             Color(c) == Color::PreviousToWhite);
                for (unsigned a = 0; a < unsigned(Alpha::Count); ++a) {
                    const auto opacity = alphaHalf(Alpha(a), tex, channel);
                    const auto look = hand::look({{rgb, opacity}});
                    if (look.stageCount != 1) {
                        std::abort();
                    }
                    const auto& s = look.stage[0];
                    values[r][c][a] = {s.source, s.operand, s.combiner, white ? 0xffffffu : 0u,
                                       s.scale};
                }
            }
        }
    }
};
inline constexpr UnitStages stages0{hand::Image0}, stages1{hand::Image1}, stages2{hand::Image2},
    stagesFixed{hand::Fixed};
inline constexpr const UnitStages* units[]{&stages0, &stages1, &stages2, &stagesFixed};
} // namespace detail

// Inputs are validated before writing out. The optional value is 0xAABBGGRR.
inline constexpr unsigned fixedUnit = 3;
[[nodiscard]] constexpr bool materialStage(MaterialStage& out, uint8_t id, unsigned unit, bool raster,
                                           uint32_t constant = 0) {
    if (!knownMaterial(id) || unit > fixedUnit) {
        return false;
    }
    const Color c = colorId(id);
    const Alpha a = alphaId(id);
    out = detail::units[unit]->values[raster][unsigned(c)][unsigned(a)];
    if (usesColorConstant(c)) {
        out.color = constant & 0xffffffu;
    }
    if (usesAlphaConstant(a)) {
        out.color |= constant & 0xff000000u;
    }
    return true;
}
} // namespace citrogx::gx
#endif
#endif
