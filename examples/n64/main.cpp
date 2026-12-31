// One source triangle, two caller states. The 3DS only sees the resulting meshes.
#include <3ds.h>
#include <citrogx/n64.hpp>
#include <citrogx/n64_rect.hpp>
#include <citrogx/n64_surface.hpp>
#include <citrogx/n64_transform.hpp>
#include <cstring>

namespace {
namespace gx = citrogx;
#include "shapes.inc"
constexpr unsigned char bytes[]{
#include "pack.inc"
};
constexpr float projection[4][4]{
    {1.f / 200, 0, 0, 0}, {0, 1.f / 120, 0, 0}, {0, 0, 1, -0.5f}, {0, 0, 0, 1}};
constexpr gx::Matrix left{{{1, 0, 0, -96}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
constexpr gx::Matrix right{{{1, 0, 0, 96}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
const gx::Pose a{&left, nullptr, nullptr, 1}, b{&right, nullptr, nullptr, 1};
// Exercise native dynamic quads on the second LCD. The same vertex material
// draws flat swatches on the left and a gradient on the right.
namespace n64 = gx::n64;
constexpr auto colors = n64::spriteCombiner(n64::SpriteColor::Vertex);
constexpr auto pixel = n64::spritePixel(n64::SpriteRaster::Opaque);
const gx::Pose unit{&n64::identity, nullptr, nullptr, 1};
constexpr N64Material paint{.image = 0xffff, .combiner = 0, .mode = N64_MODES};

bool swatches(const n64::Bank& palette) {
    constexpr n64::rect::Screen screen{320, 240};
    auto* v = gx::vertices<N64Vertex>(16);
    if (!v || !gx::lowerScreen(0x101526ff)) {
        return false;
    }
    gx::viewport(0, 0, 320, 240);
    gx::scissor(0, 0, 320, 240);
    gx::flat(screen.canvas().m);
    constexpr unsigned rgb[]{0xfd4c52ff, 0x2ce5a7ff, 0x5684ffff};
    for (unsigned i = 0; i < 3; ++i) {
        const int y = 312 + int(i) * 120;
        n64::rect::fill(v + 4 * i, {128, short(y), 596, short(y + 96)}, rgb[i], false);
    }
    n64::rect::fill(v + 12, {684, 312, 1152, 648}, rgb[0], false);
    for (unsigned i = 0; i < 3; ++i) {
        std::memcpy(v[13 + i].color, v[4 * ((i + 1) % 3)].color, 4);
    }
    n64::draw(palette, paint, &unit, {}, v, nullptr, 24);
    gx::upperScreen();
    return true;
}
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    gx::n64::Bank bank{}, palette{};
    palette.tables = {0, &colors, 1, &pixel, 1};
    bool first = true;
    auto* pack = static_cast<N64Pack*>(linearMemAlign(sizeof bytes, 128));
    bool ok = pack && gx::n64::startSpecialized();
    if (ok) {
        std::memcpy(pack, bytes, sizeof bytes);
        GSPGPU_FlushDataCache(pack, sizeof bytes);
        ok = pack->size == sizeof bytes && gx::n64::open(bank, pack, n64Tables);
        while (ok && aptMainLoop() && !gx::stopped()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) {
                break;
            }
            const auto next = gx::refreshes() + 1;
            gx::beginStep(1);
            if (gx::stopped()) {
                break;
            }
            gx::clearColor(0x101526ff);
            gx::viewport(0, 0, 400, 240);
            gx::scissor(0, 0, 400, 240);
            gx::flat(projection);
            gx::n64::draw(bank, *solid, &a, {});
            gx::n64::draw(bank, *gradient, &b, {});
            if (first) {
                ok = swatches(palette);
                first = false;
            }
            gx::endStep();
            gx::waitRefresh(next);
        }
        gx::finish();
        ok = ok && !gx::stopped() && !gx::numbers().lost;
        if (!gx::stopped()) {
            gx::n64::close(bank);
        }
        gx::stop();
    }
    if (pack && !gx::stopped()) {
        linearFree(pack);
    }
    gfxExit();
    return ok ? 0 : 1;
}
