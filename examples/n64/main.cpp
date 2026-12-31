// One source triangle, two caller states. The 3DS only sees the resulting meshes.
#include <3ds.h>
#include <citrogx/n64.hpp>
#include <cstring>

namespace {
namespace gx = citrogx;
#include "shapes.inc"
constexpr unsigned char bytes[]{
#include "pack.inc"
};
constexpr float projection[4][4]{{1.f / 200, 0, 0, 0}, {0, 1.f / 120, 0, 0},
                                 {0, 0, 1, -0.5f}, {0, 0, 0, 1}};
constexpr gx::Matrix left{{{1, 0, 0, -96}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
constexpr gx::Matrix right{{{1, 0, 0, 96}, {0, 1, 0, 0}, {0, 0, 1, 0}}};
const gx::Pose a{&left, nullptr, nullptr, 1}, b{&right, nullptr, nullptr, 1};
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    gx::n64::Bank bank{};
    auto* pack = static_cast<N64Pack*>(linearMemAlign(sizeof bytes, 128));
    bool ok = pack && gx::n64::start();
    if (ok) {
        std::memcpy(pack, bytes, sizeof bytes);
        GSPGPU_FlushDataCache(pack, sizeof bytes);
        ok = pack->size == sizeof bytes && gx::n64::open(bank, pack, n64Tables);
        while (ok && aptMainLoop() && !gx::stopped()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) break;
            const auto next = gx::refreshes() + 1;
            gx::beginStep(1);
            if (gx::stopped()) break;
            gx::clearColor(0x101526ff);
            gx::viewport(0, 0, 400, 240);
            gx::scissor(0, 0, 400, 240);
            gx::flat(projection);
            gx::n64::draw(bank, *solid, &a, {});
            gx::n64::draw(bank, *gradient, &b, {});
            gx::endStep();
            gx::waitRefresh(next);
        }
        gx::finish();
        ok = ok && !gx::stopped() && !gx::numbers().lost;
        if (!gx::stopped()) gx::n64::close(bank);
        gx::stop();
    }
    if (pack && !gx::stopped()) linearFree(pack);
    gfxExit();
    return ok ? 0 : 1;
}
