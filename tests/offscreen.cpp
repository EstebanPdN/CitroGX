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

// Sample the complete layer at 1x and its first 112 rows at 2x on the same target.
// A single yellow texel checks the four pixels of one enlarged texel and its edges.
bool checkLayer(std::uint16_t* rgb) {
    static constexpr auto solid = look({{keep(Raster), keep(Raster)}});
    static constexpr auto sampled = look({{keep(Image0), keep(Image0)}});
    static constexpr auto write = surface(solid, pixels(Opaque, Opaque, NoDepth));
    const auto block = [](float x, float y, float size, u8 r, u8 g, u8 b) {
        auto* v = gx::quads<gx::PlainVertex>(&write, gx::eye());
        if (!v) {
            return false;
        }
        v[0] = {x, y, -.5f, {r, g, b, 255}};
        v[1] = {x + size, y, -.5f, {r, g, b, 255}};
        v[2] = {x + size, y + size, -.5f, {r, g, b, 255}};
        v[3] = {x, y + size, -.5f, {r, g, b, 255}};
        return true;
    };
    gx::beginStep(1);
    if (gx::stopped() || !gx::beginLayer()) {
        std::puts("  Layer unavailable");
        return false;
    }
    constexpr float layer[4][4]{{2 / 128.f, 0, 0, -1}, {0, -2 / 128.f, 0, 1},
                                {0, 0, 1, 0}, {0, 0, 0, 1}};
    gx::flat(layer);
    const bool drawn = block(0, 0, 64, 255, 0, 0) && block(64, 0, 64, 0, 255, 0) &&
                       block(0, 64, 64, 0, 0, 255) && block(64, 64, 64, 255, 255, 255) &&
                       block(37, 41, 1, 255, 255, 0);
    gx::picture();
    if (gx::beginLayer(2) || gx::layerImage(2) || !gx::beginLayer(1)) {
        return false;
    }
    gx::flat(layer);
    auto first = surface(sampled, pixels(Opaque, NoDepth));
    first.image[0] = gx::layerImage(0);
    auto* columns = gx::quads(gx::keepSurface(first), gx::eye(), 128);
    if (!columns) {
        return false;
    }
    for (int x = 0; x < 128; ++x, columns += 4) {
        const float s = (x + .5f) / 128;
        columns[0] = {float(x), 0, -.5f, s, 1, {}};
        columns[1] = {float(x + 1), 0, -.5f, s, 1, {}};
        columns[2] = {float(x + 1), 128, -.5f, s, 0, {}};
        columns[3] = {float(x), 128, -.5f, s, 0, {}};
    }
    gx::picture();
    constexpr float screen[4][4]{{2 / 400.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1},
                                 {0, 0, 1, 0}, {0, 0, 0, 1}};
    gx::flat(screen);
    auto paint = surface(sampled, pixels(Opaque, NoDepth));
    paint.image[0] = gx::layerImage(1);
    auto* stored = gx::keepSurface(paint);
    auto* v = stored ? gx::quads(stored, gx::eye(), 2) : nullptr;
    if (!drawn || !v || !paint.image[0]) {
        std::puts("  Layer recording failed");
        return false;
    }
    v[0] = {4, 8, -.5f, 0, 1, {}};
    v[1] = {260, 8, -.5f, 1, 1, {}};
    v[2] = {260, 232, -.5f, 1, .125f, {}};
    v[3] = {4, 232, -.5f, 0, .125f, {}};
    v[4] = {264, 8, -.5f, 0, 1, {}};
    v[5] = {392, 8, -.5f, 1, 1, {}};
    v[6] = {392, 136, -.5f, 1, 0, {}};
    v[7] = {264, 136, -.5f, 0, 0, {}};
    const unsigned step = gx::step();
    gx::readPicture(rgb);
    if (!gx::endOffscreenStep() || !gx::waitDrawn(step)) {
        std::puts("  Layer submission failed");
        return false;
    }
    unsigned errors = 0;
    const auto expect = [&](unsigned x, unsigned y, unsigned wanted) {
        const unsigned got = rgb[x * 240 + 239 - y];
        if (got != wanted && errors++ < 6) {
            std::printf("  (%3u,%3u) %04X expected %04X\n", x, y, got, wanted);
        }
    };
    expect(264, 8, 0xf800);
    expect(391, 8, 0x07e0);
    expect(264, 135, 0x001f);
    expect(391, 135, 0xffff);
    expect(301, 49, 0xffe0);
    for (unsigned y = 89; y <= 92; ++y) {
        for (unsigned x = 77; x <= 80; ++x) {
            const bool yellow = (x == 78 || x == 79) && (y == 90 || y == 91);
            expect(x, y, yellow ? 0xffe0 : 0xf800);
        }
    }
    std::printf("\n  RGBA8 layer 1x/2x   %s\n", errors ? "FAIL" : "OK");
    return !errors;
}

// Update the lower tile row in a second submission. The upper one must survive.
bool checkPlane(std::uint16_t* rgb) {
    static constexpr auto sample = look({{keep(Image0), keep(Image0)}});
    constexpr float projection[4][4]{{2 / 400.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1},
                                     {0, 0, 1, 0}, {0, 0, 0, 1}};
    constexpr std::uint32_t colors[]{0xff0000ff, 0x00ff00ff, 0x0000ffff,
                                      0xffffffff, 0xffff00ff, 0xff00ffff};
    constexpr unsigned packed[]{0xf800, 0x07e0, 0x001f, 0xffff, 0xffe0, 0xf81f};
    if (gx::planeRows(0, 8)) {
        std::puts("  Plane accepted outside step");
        return false;
    }
    for (unsigned pass = 0; pass < 2; ++pass) {
        gx::beginStep(1);
        if (gx::stopped() || gx::planeRows(0, 0) || gx::planeRows(1, 8) || gx::planeRows(0, 7) ||
            gx::planeRows(504, 16) || gx::planeRows(512, 8)) {
            std::puts("  Plane range check failed");
            return false;
        }
        auto* rows = pass ? gx::planeRows(8, 8) : gx::planeRows(0, 16);
        if (!rows || gx::planeRows(16, 8)) {
            std::puts("  Plane allocation check failed");
            return false;
        }
        for (unsigned y = 0; y < (pass ? 8u : 16u); ++y) {
            for (unsigned x = 0; x < 256; ++x) {
                rows[y * 256 + x] = colors[pass * 4 + (y / 8) * 2 + x / 128];
            }
        }
        gx::viewport(0, 0, 400, 240);
        gx::scissor(0, 0, 400, 240);
        gx::flat(projection);
        auto paint = surface(sample, pixels(Opaque, NoDepth));
        paint.image[0] = gx::planeImage();
        auto* stored = gx::keepSurface(paint);
        auto* v = stored ? gx::quads(stored, gx::eye()) : nullptr;
        if (!paint.image[0] || !v) {
            std::puts("  Plane recording failed");
            return false;
        }
        constexpr float bottom = 1.f - 16.f / 512;
        v[0] = {0, 0, -.5f, 0, 1, {}};
        v[1] = {256, 0, -.5f, 1, 1, {}};
        v[2] = {256, 16, -.5f, 1, bottom, {}};
        v[3] = {0, 16, -.5f, 0, bottom, {}};
        const unsigned step = gx::step();
        gx::readPicture(rgb);
        if (!gx::endOffscreenStep() || !gx::waitDrawn(step)) {
            std::puts("  Plane submission failed");
            return false;
        }
        for (unsigned y = 0; y < 16; ++y) {
            for (unsigned x = 0; x < 256; ++x) {
                const unsigned expected = packed[(y < 8 ? 0 : 2 + 2 * pass) + x / 128];
                const unsigned got = rgb[x * 240 + 239 - y];
                if (got != expected) {
                    std::printf("  Plane %u (%u,%u) %04X expected %04X\n", pass, x, y, got, expected);
                    return false;
                }
            }
        }
    }
    std::puts("  Plane rows retained OK");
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
    ok &= checkLayer(rgb);
    ok &= checkPlane(rgb);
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
