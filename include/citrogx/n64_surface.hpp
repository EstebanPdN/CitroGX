// Native sprite materials. Build these tables once and select them by number on each draw.
#ifndef CITROGX_N64_SURFACE_HPP
#define CITROGX_N64_SURFACE_HPP

#include "citrogx/hand.hpp"
#include "citrogx/n64_combiner.hpp"

#include <initializer_list>

namespace citrogx::n64 {

// T = texture, V = vertex, P = primitive, E = environment. The columns give RGB and alpha.
enum class SpriteColor : std::uint8_t {
    Texture,               // T               T
    TexturePrimitive,      // T * P           T * P
    TexturePrimitiveAlpha, // T * P           P
    TextureEnvironment,    // T * E           T
    TextureVertex,         // T * V           T * V
    TextureVertexRgb,      // T * V           T
    Primitive,             // P               P
    PrimitiveTextureAlpha, // P               T
    PrimitiveMask,         // P               T * P
    VertexTextureAlpha,    // V               T
    VertexMask,            // V               T * V
    VertexPrimitiveMask,   // V               T * P
    Interpolate,           // E + (P - E) * T T * P
    TintAndAdd,            // T * (1 - E) + P T * P
    Vertex,                // V               V
    Shadow,                // black           T * V
    LumaVertex,            // luma(T) * V     T * V
    Count
};

enum class SpriteRaster : std::uint8_t { Opaque, Cutout, Edge, Blend, BlendCutout, Count };
enum class SpriteSpace : std::uint8_t { Screen, World };

namespace detail {
struct SpriteStage {
    hand::Half rgb, alpha;
    N64Constant binding = N64_ZERO;
    std::uint32_t literal = 0;
};

constexpr N64Combiner spriteStages(std::initializer_list<SpriteStage> stages) {
    if (!stages.size() || stages.size() > 6) {
        return {};
    }
    native::Look look{};
    CombinerStage words[6]{};
    for (const auto& stage : stages) {
        const unsigned i = look.stageCount;
        hand::addStage(look, {stage.rgb, stage.alpha});
        if (look.stageCount != i + 1) {
            return {};
        }
        const auto& t = look.stage[i];
        const auto binding = std::uint8_t(stage.binding);
        words[i] = {t.source, t.operand, t.combiner, t.scale, stage.literal, binding, binding};
    }
    return combiner(words, look.stageCount);
}
} // namespace detail

// Only Primitive and Vertex work without an image. Invalid choices return an empty combiner.
constexpr N64Combiner spriteCombiner(SpriteColor color) {
    using namespace hand;
    using detail::spriteStages;
    using enum SpriteColor;
    constexpr auto texture = keep(Image0), vertex = keep(Raster), fixed = keep(Fixed);
    constexpr auto tinted = times(Image0, Fixed), shaded = times(Image0, Raster);
    switch (color) {
    case Texture:
        return spriteStages({{texture, texture}});
    case TexturePrimitive:
        return spriteStages({{tinted, tinted, N64_PRIMITIVE}});
    case TexturePrimitiveAlpha:
        return spriteStages({{tinted, fixed, N64_PRIMITIVE}});
    case TextureEnvironment:
        return spriteStages({{tinted, texture, N64_ENVIRONMENT}});
    case TextureVertex:
        return spriteStages({{shaded, shaded}});
    case TextureVertexRgb:
        return spriteStages({{shaded, texture}});
    case Primitive:
        return spriteStages({{fixed, fixed, N64_PRIMITIVE}});
    case PrimitiveTextureAlpha:
        return spriteStages({{fixed, texture, N64_PRIMITIVE}});
    case PrimitiveMask:
        return spriteStages({{fixed, tinted, N64_PRIMITIVE}});
    case VertexTextureAlpha:
        return spriteStages({{vertex, texture}});
    case VertexMask:
        return spriteStages({{vertex, shaded}});
    case VertexPrimitiveMask:
        return spriteStages({{vertex, tinted, N64_PRIMITIVE}});
    case Interpolate:
        return spriteStages({{fixed, texture, N64_ENVIRONMENT},
                             {mix(Before, Fixed, Image0), times(Before, Fixed), N64_PRIMITIVE}});
    case TintAndAdd:
        return spriteStages({{times(Image0, inverse(Fixed)), texture, N64_ENVIRONMENT},
                             {add(Before, Fixed), times(Before, Fixed), N64_PRIMITIVE}});
    case Vertex:
        return spriteStages({{vertex, vertex}});
    case Shadow:
        return spriteStages({{fixed, shaded}});
    case LumaVertex: {
        // Signed DOT3 with approximate Rec. 601 weights, then shift back to unsigned intensity.
        constexpr Half dot{6, Image0, Fixed, Before, 0};
        return spriteStages({{dot, shaded, N64_ZERO, 0xFF87A592},
                             {add(Before, Fixed), keep(Before), N64_ZERO, 0xFF808080},
                             {times(Before, Raster), keep(Before)}});
    }
    default:
        return {};
    }
}

// TintAndAdd with a separate first stage for the inverted environment color.
constexpr N64Combiner inverseTintCombiner() {
    using namespace hand;
    return detail::spriteStages({{keep(inverse(Fixed)), keep(Image0), N64_ENVIRONMENT},
                                 {times(Before, Image0), keep(Before)},
                                 {add(Before, Fixed), times(Before, Fixed), N64_PRIMITIVE}});
}

// Screen sprites ignore depth. World sprites test strict depth and write it except in Blend.
// Cutout, Edge and BlendCutout keep alpha above 0, 48 and 8 respectively.
constexpr N64Pixel spritePixel(SpriteRaster raster, SpriteSpace space = SpriteSpace::Screen) {
    using enum SpriteRaster;
    using native::Compare;
    if (raster >= Count || space > SpriteSpace::World) {
        return {};
    }
    const bool blend = raster == Blend || raster == BlendCutout;
    const bool cut = raster == Cutout || raster == Edge || raster == BlendCutout;
    const auto alpha =
        native::alphaWord(cut ? Compare::Greater : Compare::Always, raster == Edge          ? 48
                                                                    : raster == BlendCutout ? 8
                                                                                            : 0);
    const auto depth =
        space == SpriteSpace::World ? hand::Depth{hand::Nearer, raster != Blend} : hand::NoDepth;
    const auto p = hand::pixels(blend ? hand::Over : hand::Opaque, depth, native::Cull::None, alpha);
    return {p.alphaTest, p.blend, p.depth, 0};
}

} // namespace citrogx::n64
#endif // CITROGX_N64_SURFACE_HPP
