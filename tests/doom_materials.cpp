#include <citrogx/doom/automap.hpp>
#include <citrogx/doom/materials.hpp>

namespace {
namespace doom = citrogx::doom;
namespace hw = citrogx::native;
namespace hand = citrogx::hand;
using Mode = doom::ScreenMode;
using Op = doom::BlendOp;
using Style = doom::SpriteStyle;
using F = hw::Factor;

// Check all modes with and without the optional overlay. Its high byte has no effect.
constexpr bool screenModes() {
    for (Mode mode : {Mode::Canvas, Mode::Image, Mode::NoTexture, Mode::Normal, Mode::Stencil,
                      Mode::Opaque, Mode::Inverse, Mode::InvertOpaque, Mode::AlphaTexture}) {
        const auto plain = doom::screenSurface(mode, 0xff000000);
        const auto tint = doom::screenSurface(mode, 0x00332211);
        const bool canvas = mode == Mode::Canvas;
        const auto compare = canvas ? hw::Compare::Always : hw::Compare::Greater;
        if (!hw::validLook(*plain.look) || !hw::validLook(*tint.look) ||
            plain.look->stageCount != (mode == Mode::AlphaTexture ? 4 : 1) ||
            tint.look->stageCount != plain.look->stageCount + !canvas ||
            (plain.look->unit[0] == hw::U_None) != (mode == Mode::NoTexture) ||
            plain.pixel.alphaTest != hw::alphaWord(compare, 0) ||
            plain.pixel.depth != (hw::kWriteColor | hw::kWriteAlpha) || tint.colors.fog[0] != 0x11 ||
            tint.colors.fog[1] != 0x22 || tint.colors.fog[2] != 0x33) {
            return false;
        }
        if (!canvas) {
            const auto& last = tint.look->stage[tint.look->stageCount - 1];
            if (last.combiner != 2 || (last.source & 0x000f00ff) != 0x000f00ef ||
                last.constant[0] != hw::P_Fog) {
                return false;
            }
        }
    }
    return true;
}
static_assert(screenModes());
static_assert(!doom::screenSurface(Mode(255)).look);
static_assert(!doom::screenSurface(Mode::Image, 0, Op(255)).look);
static_assert(doom::screenSurface(Mode::Normal).look == doom::screenSurface(Mode::Image).look);
static_assert(doom::screenSurface(Mode::Canvas).look->stage[0].constant[3] == hw::P_One);
static_assert(doom::screenSurface(Mode::Normal).look->stage[0].combiner == 0x00010001);
static_assert(doom::screenSurface(Mode::Stencil).look->stage[0].combiner == 0x00010000);
static_assert(doom::screenSurface(Mode::Opaque).look->stage[0].combiner == 1);
static_assert(doom::screenSurface(Mode::Inverse).look->stage[0].operand == 1);
static_assert(doom::screenSurface(Mode::InvertOpaque).look->stage[0].operand == 1);
static_assert(doom::screenSurface(Mode::InvertOpaque).look->stage[0].combiner == 1);

constexpr auto luminance = doom::screenSurface(Mode::AlphaTexture);
static_assert(luminance.colors.konst[0][0] == 77 && luminance.colors.konst[0][1] == 143 &&
              luminance.colors.konst[0][2] == 37);
static_assert(luminance.look->stage[0].constant[0] == hw::P_Konst);
static_assert(luminance.look->stage[1].constant[0] == hw::P_Konst + 1);
static_assert(luminance.look->stage[2].constant[0] == hw::P_Konst + 2);
static_assert((luminance.look->stage[3].operand & 0xff000) == 0x20000);

constexpr auto subtract = doom::screenSurface(Mode::Image, 0, Op::Subtract, {F::One, F::Destination});
constexpr auto reverse = doom::screenSurface(Mode::Image, 0, Op::ReverseSubtract, hand::Over);
static_assert(subtract.pixel.blend == (hw::blendWord(F::One, F::Destination) | 0x0101));
static_assert(reverse.pixel.blend == (hw::blendWord(F::SourceAlpha, F::OneMinusSourceAlpha) | 0x0202));

constexpr auto wall = doom::worldSurface({.fogColor = 0xaa785634});
constexpr auto solid = doom::worldSurface({.textured = false});
constexpr auto mask = doom::worldSurface({.masked = true});
constexpr auto sky = doom::worldSurface({.sky = true});
static_assert(wall.pixel == hand::pixels(hand::Opaque, hand::Opaque, {hand::Nearer, true}));
static_assert(wall.colors.fog[0] == 0x34 && wall.colors.fog[1] == 0x56 && wall.colors.fog[2] == 0x78);
static_assert(wall.look->stage[1].combiner == 4 && wall.look->stage[1].operand == 0x200);
static_assert(solid.look->unit[0] == hw::U_None && solid.pixel == wall.pixel);
static_assert(mask.pixel.depth == wall.pixel.depth && mask.look->stage[0].combiner == 0x00000001);
static_assert((mask.look->stage[0].source >> 16 & 15) == 3); // Its alpha comes from the texture alone.
static_assert(mask.pixel.alphaTest == hw::alphaWord(hw::Compare::Greater, 0));
static_assert(sky.pixel.depth == (hw::kWriteColor | hw::kWriteAlpha));

constexpr bool sprites() {
    for (Style style : {Style::Add, Style::Stencil, Style::Translucent}) {
        for (unsigned alpha : {0u, 102u, 255u}) {
            const auto s = doom::worldSurface({.style = style, .alpha = std::uint8_t(alpha)});
            const auto dst = style == Style::Add ? F::One : F::OneMinusConstantAlpha;
            if (s.blendColor != alpha << 24 || s.pixel.alphaTest != mask.pixel.alphaTest ||
                s.pixel.blend != hw::blendWord(F::ConstantAlpha, dst, F::One, F::Zero) ||
                s.pixel.depth !=
                    hw::depthWord(hw::Compare::Greater, hw::kWriteColor | hw::kWriteAlpha) ||
                s.look->stage[0].combiner != (style == Style::Stencil ? 0u : 1u) ||
                (s.look->stage[0].source >> 16 & 15) != 3) {
                return false;
            }
        }
    }
    return true;
}
static_assert(sprites());
static_assert(doom::CellMap{102, 78}.valid());
static_assert(doom::CellMap{128, 128}.valid());
static_assert(!doom::CellMap{0, 1}.valid());
static_assert(!doom::CellMap{1, 129}.valid());
static_assert(!doom::worldSurface({.style = Style(255)}).look);
} // namespace

int main() {
    return 0;
}
