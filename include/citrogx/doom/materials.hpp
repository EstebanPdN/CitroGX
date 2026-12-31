// Fixed-function materials for Doom-style draws. Bind the texture to Surface::image[0].
// All looks have static storage. Keep the surface and its image alive for the step.
#ifndef CITROGX_DOOM_MATERIALS_HPP
#define CITROGX_DOOM_MATERIALS_HPP

#include "citrogx/hand.hpp"

#include <cstdint>

namespace citrogx::doom {

enum class ScreenMode : std::uint8_t {
    Canvas,       // Copy RGB and force alpha to one. Ignore tint and overlay.
    Image,        // Multiply texture and vertex RGBA.
    NoTexture,    // Use vertex RGBA.
    Normal,       // Same inputs as Image for a regular textured draw.
    Stencil,      // Color the texture mask with vertex RGB.
    Opaque,       // Ignore texture alpha. Keep vertex alpha.
    Inverse,      // Invert texture RGB before multiplication.
    InvertOpaque, // Invert texture RGB and ignore texture alpha.
    AlphaTexture  // Multiply the mask by texture luminance. Use vertex RGB.
};

enum class BlendOp : std::uint8_t { Add, Subtract, ReverseSubtract };
enum class SpriteStyle : std::uint8_t { Opaque, Translucent, Add, Stencil };

struct WorldMaterial {
    bool textured = true;
    bool masked = false; // Reject zero alpha. Blended sprites always do this.
    bool sky = false;    // Disable depth reads and writes.
    SpriteStyle style = SpriteStyle::Opaque;
    std::uint8_t alpha = 255;   // Constant sprite opacity, independent of the mask.
    std::uint32_t fogColor = 0; // 0xAABBGGRR. Only RGB contributes.
};

namespace detail {
using namespace hand;

inline constexpr auto kLit = times(Image0, Raster);
inline constexpr auto kInverse = times(inverse(Image0), Raster);
inline constexpr auto kVertex = keep(Raster);
inline constexpr auto kPrevious = keep(Before);
inline constexpr Stage kFog{mix(Fixed, Before, alphaOf(Raster)), kPrevious, FogColor};

// Build the extra stage only for draws with a nonzero RGB overlay.
struct ScreenLooks {
    native::Look plain, tinted;

    constexpr explicit ScreenLooks(native::Look base) : plain(base), tinted(base) {
        addStage(tinted, {add(Before, Fixed), kPrevious, FogColor});
    }
    constexpr const native::Look* select(bool tint) const { return tint ? &tinted : &plain; }
};

inline constexpr auto kCanvas = look({{keep(Image0), keep(Fixed), Full}});
inline constexpr ScreenLooks kImage{look({{kLit, kLit}})};
inline constexpr ScreenLooks kSolid{look({{kVertex, kVertex}})};
inline constexpr ScreenLooks kStencil{look({{kVertex, kLit}})};
inline constexpr ScreenLooks kOpaque{look({{kLit, kVertex}})};
inline constexpr ScreenLooks kInverted{look({{kInverse, kLit}})};
inline constexpr ScreenLooks kInvertOpaque{look({{kInverse, kVertex}})};
// Preserve the combined alpha while accumulating the weighted RGB channels.
inline constexpr ScreenLooks kAlphaTexture{look({
    {times(redOf(Image0), Fixed), kLit, all(K0[0])},
    {timesAdd(greenOf(Image0), Fixed, Before), kPrevious, all(K0[1])},
    {timesAdd(blueOf(Image0), Fixed, Before), kPrevious, all(K0[2])},
    {kVertex, times(Before, redOf(Before))},
})};

constexpr const native::Look* screenLook(ScreenMode mode, bool tint) {
    switch (mode) {
    case ScreenMode::Canvas:
        return &kCanvas;
    case ScreenMode::Image:
    case ScreenMode::Normal:
        return kImage.select(tint);
    case ScreenMode::NoTexture:
        return kSolid.select(tint);
    case ScreenMode::Stencil:
        return kStencil.select(tint);
    case ScreenMode::Opaque:
        return kOpaque.select(tint);
    case ScreenMode::Inverse:
        return kInverted.select(tint);
    case ScreenMode::InvertOpaque:
        return kInvertOpaque.select(tint);
    case ScreenMode::AlphaTexture:
        return kAlphaTexture.select(tint);
    }
    return nullptr;
}

inline constexpr auto kWorldSolid = look({{kVertex, kVertex}, kFog});
inline constexpr auto kWorldTexture = look({{kLit, kVertex}, kFog});
// The alpha test must see the texture alone. Vertex alpha is zero where the fog is complete.
inline constexpr auto kWorldMask = look({{kLit, keep(Image0)}, kFog});
inline constexpr auto kWorldStencil = look({{kVertex, keep(Image0)}, kFog});

constexpr void setRgb(Surface& s, std::uint32_t color) {
    s.colors.fog[0] = std::uint8_t(color);
    s.colors.fog[1] = std::uint8_t(color >> 8);
    s.colors.fog[2] = std::uint8_t(color >> 16);
}
} // namespace detail

// Add the RGB overlay (0xAABBGGRR) after shading. Apply the same factors and operation
// to RGB and alpha. Use hand::Opaque for a direct copy and hand::Over for straight alpha.
// Invalid modes or operations return a surface with no look.
constexpr Surface screenSurface(ScreenMode mode, std::uint32_t overlay = 0, BlendOp op = BlendOp::Add,
                                hand::Blend blend = hand::Over) {
    const auto* program = detail::screenLook(mode, (overlay & 0xffffffu) != 0);
    if (!program || op > BlendOp::ReverseSubtract) {
        return {};
    }
    const auto test = mode == ScreenMode::Canvas ? native::Compare::Always : native::Compare::Greater;
    auto state =
        hand::pixels(blend, blend, hand::NoDepth, native::Cull::None, native::alphaWord(test, 0));
    // PICA BLEND_FUNC stores the RGB equation in bits 0–2 and the alpha equation in bits 8–10.
    const auto equation = std::uint32_t(op);
    state.blend |= equation | (equation << 8);
    auto result = hand::surface(*program, state);
    detail::setRgb(result, overlay);
    if (mode == ScreenMode::AlphaTexture) {
        result.colors.konst[0][0] = 77;
        result.colors.konst[0][1] = 143;
        result.colors.konst[0][2] = 37;
    }
    return result;
}

// Vertex RGB lights the texture. Vertex alpha interpolates from fog to the lit color.
// Draw the sky first, opaque and masked geometry next, then blended sprites from far to near.
// Stencil uses the texture's alpha as a shape and the vertex color as its fill.
constexpr Surface worldSurface(WorldMaterial options) {
    using F = native::Factor;
    if (options.style > SpriteStyle::Stencil) {
        return {};
    }
    const bool blended = options.style != SpriteStyle::Opaque;
    const bool cutout = options.masked || blended;
    const auto& program = !options.textured                       ? detail::kWorldSolid
                          : options.style == SpriteStyle::Stencil ? detail::kWorldStencil
                          : cutout                                ? detail::kWorldMask
                                                                  : detail::kWorldTexture;
    const auto depth = options.sky ? hand::NoDepth : hand::Depth{hand::Nearer, !blended};
    const auto test = cutout ? native::Compare::Greater : native::Compare::Always;
    const auto destination = options.style == SpriteStyle::Add ? F::One : F::OneMinusConstantAlpha;
    const auto blend = blended ? hand::Blend{F::ConstantAlpha, destination} : hand::Opaque;
    const auto state =
        hand::pixels(blend, hand::Opaque, depth, native::Cull::None, native::alphaWord(test, 0));
    auto result = hand::surface(program, state);
    if (blended) {
        result.blendColor = std::uint32_t(options.alpha) << 24;
    }
    detail::setRgb(result, options.fogColor);
    return result;
}

} // namespace citrogx::doom

#endif // CITROGX_DOOM_MATERIALS_HPP
