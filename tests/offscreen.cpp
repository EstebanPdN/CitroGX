#include <citrogx/cadence.hpp>
#include <citrogx/hand.hpp>
#include <3ds.h>
#include <cstdio>
#include <cstring>

namespace {
namespace gx = citrogx;
using namespace gx::hand;
using gx::native::Factor;

constexpr auto mask = look({{keep(Raster), keep(Image0)}});
constexpr auto ink =
    pixels({Factor::ConstantAlpha, Factor::OneMinusConstantAlpha}, NoDepth, gx::native::Cull::None,
           gx::native::alphaWord(gx::native::Compare::Greater, 0));
constexpr unsigned alphas[]{102, 0, 255};
std::uint8_t before[gx::kCaptureBytes], after[gx::kCaptureBytes];

// Three red panels over blue on the LCD, then over green in the private pass.
// The bottom quarter of each panel must show only the background.
bool panels(bool offscreen) {
    constexpr float projection[4][4]{{2 / 400.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1},
                                     {0, 0, 1, 0}, {0, 0, 0, 1}};
    gx::viewport(0, 0, 400, 240);
    gx::scissor(0, 0, 400, 240);
    gx::flat(projection);
    gx::clearColor(offscreen ? 0x00ff00ff : 0x0000ffff);
    auto* image = gx::keepImage(gx::native::PixelFormat::A8, 3, 3);
    if (!image) {
        return false;
    }
    image->minFilter = image->magFilter = 0;
    auto* a = static_cast<std::uint8_t*>(gx::pixelsOf(image));
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            a[gx::native::texelIndex(x, y, 8)] = y < 6 ? 255 : 0;
        }
    }
    auto paint = surface(mask, ink);
    paint.image[0] = image;
    float x = 10;
    for (unsigned alpha : alphas) {
        paint.blendColor = alpha << 24;
        auto* stored = gx::keepSurface(paint);
        auto* v = stored ? gx::quads(stored, gx::eye()) : nullptr;
        if (!v) {
            return false;
        }
        v[0] = {x, 20, -.5f, 0, 1, {255, 0, 0, 255}};
        v[1] = {x + 120, 20, -.5f, 1, 1, {255, 0, 0, 255}};
        v[2] = {x + 120, 220, -.5f, 1, 0, {255, 0, 0, 255}};
        v[3] = {x, 220, -.5f, 0, 0, {255, 0, 0, 255}};
        x += 130;
    }
    return true;
}

bool check(std::uint16_t* rgb) {
    gx::beginStep(1);
    if (gx::stopped() || !panels(false)) {
        return false;
    }
    gx::endStep();
    gx::finish();
    if (!gx::awaitLatest() || !gx::capture(before)) {
        std::puts("Initial LCD capture failed");
        return false;
    }
    const auto shown = gx::cadence().shown;
    std::memset(rgb, 0, 400 * 240 * sizeof(*rgb));
    gx::beginStep(1);
    if (gx::stopped() || !panels(true)) {
        return false;
    }
    const unsigned step = gx::step();
    gx::readPicture(rgb);
    if (!gx::endOffscreenStep() || !gx::waitDrawn(step)) {
        std::puts("Offscreen submission failed");
        return false;
    }
    const auto sample = [rgb](unsigned x, unsigned y) { return rgb[x * 240 + 239 - y]; };
    bool ok = true;
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned x = 70 + i * 130;
        const unsigned alpha = alphas[i];
        const unsigned expected = ((alpha >> 3) << 11) | (((255 - alpha) >> 2) << 5);
        const unsigned color = sample(x, 90), hole = sample(x, 195);
        const bool pass = color == expected && hole == 0x07e0;
        std::printf("  %3u     %04X     %04X    %s\n", alpha, color, hole, pass ? "OK" : "FAIL");
        ok &= pass;
    }
    // Allow a stray display transfer to reach the LCD before comparing the full buffers.
    gx::waitRefresh(gx::refreshes() + 2);
    const bool held = gx::awaitLatest() && gx::cadence().shown == shown && gx::capture(after) &&
                      std::memcmp(before, after, sizeof before) == 0;
    std::printf("\n  LCD unchanged    %s\n", held ? "OK" : "FAIL");
    return ok && held && !gx::numbers().lost && !gx::stopped();
}
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    consoleInit(GFX_BOTTOM, nullptr);
    std::puts("\n  CitroGX   Offscreen RGB565\n\n  Alpha   Color    Mask");
    auto* rgb = static_cast<std::uint16_t*>(linearMemAlign(400 * 240 * 2, gx::native::kGpuAlign));
    const bool started = rgb && gx::start();
    const bool ok = started && check(rgb);
    std::printf("\n  %s\n\n  START   Exit\n", ok ? "PASS" : "FAIL");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        gspWaitForVBlank();
    }
    if (started) {
        gx::stop();
    }
    if (rgb && !gx::stopped()) {
        linearFree(rgb);
    }
    gfxExit();
    return ok ? 0 : 1;
}
