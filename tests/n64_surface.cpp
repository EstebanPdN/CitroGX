#include <citrogx/n64_surface.hpp>

namespace {
using namespace citrogx::n64;
namespace gpu = citrogx::native;

// The first argument occupies the low nibble. Check only inputs that the GPU reads.
constexpr unsigned mask(unsigned op) {
    return op == 0 ? 0xF : op == 4 ? 0xFFF : 0xFF;
}
constexpr bool stage(const N64Combiner& c, unsigned i, unsigned rgb, unsigned alpha, unsigned colorOp,
                     unsigned alphaOp, N64Constant binding = N64_ZERO, unsigned operand = 0,
                     unsigned literal = 0) {
    const auto* w = c.words + 6 * i;
    return i < c.stages && (w[0] & mask(colorOp)) == rgb && (w[0] >> 16 & mask(alphaOp)) == alpha &&
           (w[2] & (mask(colorOp) | (mask(alphaOp) << 12))) == operand &&
           w[3] == (colorOp | alphaOp << 16) && w[4] == literal && w[5] == 0 && c.color[i] == binding &&
           c.alpha[i] == binding;
}

constexpr bool colors() {
    using enum SpriteColor;
    constexpr auto one = [](SpriteColor code, unsigned rgb, unsigned alpha, N64Constant k = N64_ZERO) {
        const auto c = spriteCombiner(code);
        return c.stages == 1 && stage(c, 0, rgb & 255, alpha & 255, rgb >> 8, alpha >> 8, k);
    };
    // Sources 0, 3, E and F are the vertex, texture, constant and previous stage.
    // The high byte distinguishes a product from a single source.
    constexpr unsigned v = 0, t = 3, k = 14, tv = 0x103, tk = 0x1E3;
    if (!one(Texture, t, t) || !one(TexturePrimitive, tk, tk, N64_PRIMITIVE) ||
        !one(TexturePrimitiveAlpha, tk, k, N64_PRIMITIVE) ||
        !one(TextureEnvironment, tk, t, N64_ENVIRONMENT) || !one(TextureVertex, tv, tv) ||
        !one(TextureVertexRgb, tv, t) || !one(Primitive, k, k, N64_PRIMITIVE) ||
        !one(PrimitiveTextureAlpha, k, t, N64_PRIMITIVE) || !one(PrimitiveMask, k, tk, N64_PRIMITIVE) ||
        !one(VertexTextureAlpha, v, t) || !one(VertexMask, v, tv) ||
        !one(VertexPrimitiveMask, v, tk, N64_PRIMITIVE) || !one(Vertex, v, v) || !one(Shadow, k, tv)) {
        return false;
    }
    const auto mix = spriteCombiner(Interpolate), add = spriteCombiner(TintAndAdd);
    const auto luma = spriteCombiner(LumaVertex), tint = inverseTintCombiner();
    return mix.stages == 2 && stage(mix, 0, k, t, 0, 0, N64_ENVIRONMENT) &&
           stage(mix, 1, 0x3FE, 0xEF, 4, 1, N64_PRIMITIVE) && add.stages == 2 &&
           stage(add, 0, 0xE3, t, 1, 0, N64_ENVIRONMENT, 0x10) &&
           stage(add, 1, 0xEF, 0xEF, 2, 1, N64_PRIMITIVE) && luma.stages == 3 &&
           stage(luma, 0, 0xE3, 3, 6, 1, N64_ZERO, 0, 0xFF87A592) &&
           stage(luma, 1, 0xEF, 15, 2, 0, N64_ZERO, 0, 0xFF808080) && stage(luma, 2, 15, 15, 1, 0) &&
           tint.stages == 3 && stage(tint, 0, k, t, 0, 0, N64_ENVIRONMENT, 1) &&
           stage(tint, 1, 0x3F, 15, 1, 0) && stage(tint, 2, 0xEF, 0xEF, 2, 1, N64_PRIMITIVE);
}

constexpr bool pixels() {
    using enum SpriteRaster;
    constexpr auto over = gpu::blendWord(gpu::Factor::SourceAlpha, gpu::Factor::OneMinusSourceAlpha);
    for (auto raster : {Opaque, Cutout, Edge, Blend, BlendCutout}) {
        const auto screen = spritePixel(raster), world = spritePixel(raster, SpriteSpace::World);
        const bool blend = raster == Blend || raster == BlendCutout;
        const auto compare =
            raster == Opaque || raster == Blend ? gpu::Compare::Always : gpu::Compare::Greater;
        const auto alpha = gpu::alphaWord(compare, raster == Edge ? 48 : raster == BlendCutout ? 8 : 0);
        const unsigned color = gpu::kWriteColor | (blend ? 0 : gpu::kWriteAlpha);
        const unsigned depth = raster == Blend ? 0 : gpu::kWriteDepth;
        if (screen.alphaTest != alpha || world.alphaTest != alpha || screen.bias || world.bias ||
            screen.blend != (blend ? over : gpu::kCover) || world.blend != screen.blend ||
            screen.depth != color ||
            world.depth != gpu::depthWord(gpu::Compare::Greater, color | depth)) {
            return false;
        }
    }
    return true;
}

constexpr detail::SpriteStage pass{citrogx::hand::keep(citrogx::hand::Image0),
                                   citrogx::hand::keep(citrogx::hand::Image0)};
static_assert(detail::spriteStages({}).count == 0);
static_assert(detail::spriteStages({pass, pass, pass, pass, pass, pass}).stages == 6);
static_assert(detail::spriteStages({pass, pass, pass, pass, pass, pass, pass}).count == 0);
static_assert(spriteCombiner(SpriteColor::Count).count == 0);
static_assert(spritePixel(SpriteRaster::Count).depth == 0);
static_assert(colors());
static_assert(pixels());
} // namespace

int main() {
    for (unsigned i = 0; i < unsigned(SpriteColor::Count); ++i) {
        const auto c = spriteCombiner(SpriteColor(i));
        if (!c.stages || c.stages > 6 || c.count != 40 || c.count > N64_COMBINER_WORDS) {
            return 1;
        }
    }
    return 0;
}
