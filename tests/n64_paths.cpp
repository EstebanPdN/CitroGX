// Submit each combination twice so the same program selection must survive both LCD targets.
#include <citrogx/n64.hpp>
#include <citrogx/n64_combiner.hpp>
#include <citrogx/n64_rect.hpp>
#include <citrogx/n64_surface.hpp>
#include <citrogx/n64_transform.hpp>
#include "picture.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace {
namespace gx = citrogx;
namespace model = gx::n64;
struct Result {
    gx::host::Picture top;
    std::vector<std::uint16_t> bottom;
};

bool renderAll(bool specialized, Result& result) {
    if (!(specialized ? model::startSpecialized() : model::start())) return false;
    constexpr auto rgb = model::spriteCombiner(model::SpriteColor::Vertex);
    constexpr auto pixel = model::spritePixel(model::SpriteRaster::Opaque);
    model::Bank bank{};
    bank.tables = {0, &rgb, 1, &pixel, 1};
    const gx::Pose pose{&model::identity, nullptr, nullptr, 1};
    N64State state{};
    state.ambient[0] = 60;
    state.light[1] = 200;
    state.direction[2] = 127;
    state.fogStart = .25f;
    state.fogScale = .5f;
    N64Material material[8]{};
    gx::beginStep(1);
    for (unsigned lcd = 0; lcd < 2; ++lcd) {
        if (lcd && !gx::lowerScreen()) return false;
        const int width = lcd ? 320 : 400;
        gx::viewport(0, 0, width, 240);
        gx::scissor(0, 0, width, 240);
        gx::flat(model::rect::Screen{width, 240}.canvas().m);
        for (unsigned i = 0; i < 8; ++i) {
            auto* v = gx::vertices<N64Vertex>(4);
            const short x = short((lcd ? 7 - i : i) * 160);
            if (!model::rect::fill(v, {x, 0, short(x + 160), 960}, 0x00107f7f, false)) return false;
            auto& m = material[i];
            m.image = 0xffff;
            m.mode = N64_MODES;
            m.flags = std::uint16_t(i);
            model::draw(bank, m, &pose, state, v, nullptr, 6);
        }
    }
    gx::upperScreen();
    gx::endStep();
    gx::finish();
    const auto* lower = gx::lowerPicture();
    if (lower) result.bottom.assign(lower, lower + 320 * 240);
    result.top = gx::host::lcd();
    const auto* gpu = gx::host::gpu();
    const bool ok = !gx::stopped() && !gx::numbers().lost && lower && result.top &&
                    gpu->broken().empty() && gpu->missing().empty();
    gx::stop();
    return ok;
}
// Texture coordinates, reflection, light and fog all reach the pixels, so each path has its own picture.
bool detailed(bool specialized, gx::host::Picture& result) {
    if (!(specialized ? model::startSpecialized() : model::start())) return false;
    // Texture times shade, then the fog color by the vertex alpha.
    constexpr model::CombinerStage stages[]{
        {3u | 14u << 16 | 14u << 20 | 14u << 24, 0, 1, 0, 0, N64_ZERO, N64_ONE},
        {14u | 15u << 4 | (15u | 15u << 4 | 15u << 8) << 16, 2u << 8, 4, 0, 0, N64_FOG, N64_ZERO}};
    constexpr auto mix = model::combiner(stages, 2);
    constexpr auto pixel = model::spritePixel(model::SpriteRaster::Opaque);
    model::Bank bank{};
    bank.tables = {0, &mix, 1, &pixel, 1};
    // The slope of the depth gives each row its own fog.
    static constexpr gx::Matrix lean{{{1, 0, 0, 0}, {0, 1, 0, 0}, {.0002f, .0001f, 1, 0}}};
    const gx::Pose pose{&lean, nullptr, nullptr, 1};
    N64State state{{}, {}, {255, 0, 200, 255}, {60, 0, 20, 0}, {90, 200, 0, 0}, {60, 0, 90, 0}, .5f, .25f, {}, {}, 0, 0, 0, 0};
    N64Material material[8]{};
    gx::beginStep(1);
    gx::flat(model::rect::Screen{400, 240, {0, 0, 1600, 960}}.canvas().m);
    auto* image = gx::keepImage(gx::native::PixelFormat::RGBA5551, 5, 5);
    std::uint32_t random = 5;
    const auto next = [&] { return (random = random * 1664525u + 1013904223u) >> 16; };
    auto* texels = image ? static_cast<std::uint16_t*>(gx::pixelsOf(image)) : nullptr;
    for (unsigned i = 0; texels && i < 1024; ++i) texels[i] = std::uint16_t(next() | 1);
    for (unsigned i = 0; i < 8; ++i) {
        auto* v = gx::vertices<N64Vertex>(24);
        if (!v || !texels) return false;
        for (unsigned q = 0; q < 6; ++q) {
            const short x = short(i * 200), y = short(q * 160);
            if (!model::rect::fill(v + 4 * q, {x, y, short(x + 190), short(y + 150)}, 0, false)) return false;
            for (unsigned k = 0; k < 4; ++k) {
                auto& one = v[4 * q + k];
                one.s = short(k * 200 + q * 31), one.t = short((k ^ 1) * 150 + q * 57);
                for (auto& c : one.color) c = std::uint8_t(next());
                one.color[k % 3] |= 64; // No normal is zero.
            }
        }
        auto& m = material[i];
        m.mode = N64_MODES;
        m.flags = std::uint16_t(i);
        m.wrapS = m.wrapT = 1;
        m.uv[0] = m.uv[1] = i & N64_REFLECT ? .5f : 1 / 1024.f;
        m.uv[2] = .3f;
        model::draw(bank, m, &pose, state, v, nullptr, 36, image);
    }
    gx::endStep();
    gx::finish();
    result = gx::host::lcd();
    const bool ok = result && !gx::numbers().lost && gx::host::gpu()->broken().empty() &&
                    gx::host::gpu()->missing().empty();
    gx::stop();
    return ok;
}
// The paths have equal geometry but different features. No two columns may look alike.
bool distinct(const gx::host::Picture& p) {
    for (unsigned a = 0; a < 8; ++a) {
        for (unsigned b = a + 1; b < 8; ++b) {
            unsigned count = 0;
            for (unsigned x = 2; x < 46; ++x) {
                for (unsigned y = 0; y < 240; ++y) {
                    const auto *one = p.at(a * 50 + x, y), *two = p.at(b * 50 + x, y);
                    count += std::abs(one[0] - two[0]) + std::abs(one[1] - two[1]) + std::abs(one[2] - two[2]) > 24;
                }
            }
            if (count < 1000) {
                std::fprintf(stderr, "flags %u and %u differ in %u pixels\n", a, b, count);
                return false;
            }
        }
    }
    return true;
}
// Draw a model to a layer, then show the layer on a second model.
bool layerPicture() {
    if (!model::start()) return false;
    constexpr N64Combiner looks[]{model::spriteCombiner(model::SpriteColor::Vertex),
                                  model::spriteCombiner(model::SpriteColor::Texture)};
    // The first state asks for depth. A layer has none, so the draw must neither read nor write it.
    constexpr auto pixel = model::spritePixel(model::SpriteRaster::Opaque);
    model::Bank bank{};
    bank.tables = {0, looks, 2, &pixel, 1};
    const gx::Pose pose{&model::identity, nullptr, nullptr, 1};
    N64Material paint{}, show{};
    paint.image = 0xffff, paint.mode = N64_OPAQUE_Z;
    show.combiner = 1, show.mode = N64_MODES, show.uv[0] = show.uv[1] = 1.f / 128;
    const auto box = [&](const N64Material& m, short x, short y, short right, short low, std::uint32_t color,
                         const gx::native::Image* image) {
        auto* v = gx::vertices<N64Vertex>(4);
        if (!v || !model::rect::fill(v, {x, y, right, low}, color, false)) return;
        v[1].s = v[2].s = 128;
        v[0].t = v[1].t = 128; // t = 1 is the top of a layer.
        model::draw(bank, m, &pose, {}, v, nullptr, 6, image);
    };
    gx::beginStep(1);
    if (!gx::beginLayer(1)) return false;
    gx::flat(model::rect::Screen{128, 128, {0, 0, 512, 512}}.canvas().m);
    box(paint, 0, 0, 512, 512, 0x00ff00ff, nullptr);
    box(paint, 0, 0, 256, 128, 0xff0000ff, nullptr); // The left half of the first quarter.
    gx::picture();
    gx::flat(model::rect::Screen{400, 240, {0, 0, 1600, 960}}.canvas().m);
    box(show, 0, 0, 1600, 960, 0xffffffff, gx::layerImage(1));
    gx::endStep();
    gx::finish();
    const auto p = gx::host::lcd();
    const auto is = [&](unsigned x, unsigned y, unsigned red, unsigned green) {
        const auto* c = p.at(x, y);
        return c[0] == red && c[1] == green && c[2] == 0;
    };
    const bool ok = p && is(100, 30, 255, 0) && is(300, 30, 0, 255) && is(100, 90, 0, 255) &&
                    is(300, 200, 0, 255) && !gx::numbers().lost && gx::host::gpu()->broken().empty();
    if (p && !ok) {
        std::fprintf(stderr, "layer: %u %u, %u %u\n", p.at(100, 30)[0], p.at(100, 30)[1], p.at(300, 30)[0],
                     p.at(300, 30)[1]);
    }
    gx::stop();
    return ok;
}
bool mipPicture() {
    if (!model::start()) return false;
    constexpr auto texture = model::spriteCombiner(model::SpriteColor::Texture);
    constexpr auto pixel = model::spritePixel(model::SpriteRaster::Opaque);
    model::Bank bank{};
    bank.tables = {0, &texture, 1, &pixel, 1};
    const gx::Pose pose{&model::identity, nullptr, nullptr, 1};
    gx::beginStep(1);
    gx::flat(model::rect::Screen{}.canvas().m);
    // Leave room after level zero for a 16 x 16 image. Deliberately use distinct colors.
    auto* t = gx::keepImage(gx::native::PixelFormat::RGBA5551, 5, 6);
    auto* v = gx::vertices<N64Vertex>(8);
    if (!t || !v) return false;
    t->height = 32;
    t->heightLog2 = 5;
    t->levels = 2;
    t->maxLevel = 8;
    t->minFilter = 5;
    t->flags |= gx::native::ImageBlended;
    auto* data = static_cast<std::uint16_t*>(gx::pixelsOf(t));
    std::fill_n(data, 1024, 0xf801);
    std::fill_n(data + 1024, 256, 0x07c1);
    N64Material paints[2]{};
    for (int i = 0; i < 2; ++i) {
        auto& m = paints[i];
        m.mode = N64_MODES;
        m.wrapS = m.wrapT = 1;
        m.uv[0] = m.uv[1] = i ? 1.f : 1.f / 128;
        const auto x = short(i * 640);
        auto* vertices = v + i * 4;
        model::rect::fill(vertices, {x, 0, short(x+640), 960}, 0xffffffff, false);
        vertices[1].s = vertices[2].s = 128;
        vertices[2].t = vertices[3].t = 128;
        model::draw(bank, m, &pose, {}, vertices, nullptr, 6, t);
    }
    gx::endStep();
    gx::finish();
    const auto p = gx::host::lcd();
    const bool ok = p && p.at(100, 120)[0] > 240 && p.at(300, 120)[1] > 240 &&
                    gx::host::gpu()->broken().empty() && !gx::numbers().lost;
    gx::stop();
    return ok;
}
} // namespace

int main() {
    if (!mipPicture()) {
        std::fprintf(stderr, "N64 minification did not select the authored second level\n");
        return 1;
    }
    if (!layerPicture()) {
        std::fprintf(stderr, "N64 models do not reach a layer\n");
        return 1;
    }
    gx::host::Picture plain, chosen;
    if (!detailed(false, plain) || !detailed(true, chosen) || !distinct(plain)) {
        std::fprintf(stderr, "N64 light, reflection or fog is missing\n");
        return 1;
    }
    if (plain.pixels != chosen.pixels) {
        std::fprintf(stderr, "N64 shader paths differ in light, reflection or fog\n");
        return 1;
    }
    Result base, split;
    if (!renderAll(false, base) || !renderAll(true, split)) {
        std::fprintf(stderr, "N64 rendering failed\n");
        return 1;
    }
    if (base.top.at(25, 120)[2] < 100 || base.top.at(75, 120)[0] < 30 ||
        base.bottom[20 * 240] == base.bottom[60 * 240]) {
        std::fprintf(stderr, "Missing lighting contrast: %u %u %04x %04x\n", base.top.at(25, 120)[2],
                     base.top.at(75, 120)[0], base.bottom[20 * 240], base.bottom[60 * 240]);
        return 1;
    }
    if (base.top.pixels != split.top.pixels || base.bottom != split.bottom) {
        std::fprintf(stderr, "N64 shader paths changed the LCD output\n");
        return 1;
    }
}
