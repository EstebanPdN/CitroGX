// Submit each combination twice so the same program selection must survive both LCD targets.
#include <citrogx/n64.hpp>
#include <citrogx/n64_rect.hpp>
#include <citrogx/n64_surface.hpp>
#include <citrogx/n64_transform.hpp>
#include "picture.hpp"
#include <cstdio>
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
} // namespace

int main() {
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
