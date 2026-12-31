// One generated scene. Compare the compact and automatic pipelines on the same geometry.
#include <citrogx/hd.hpp>
#include <3ds.h>
#include <cmath>
#include <cstdio>

namespace {
namespace gx = render;
using namespace gx::hand;
using namespace citrogx::hd;
constexpr auto flatColor = look({{keep(Raster), keep(Raster)}});
constexpr auto ink = surface(flatColor, pixels(Opaque, NoDepth));
constexpr auto shadow = look({{keep(Raster), times(Image0, Raster)}});
constexpr float screen[4][4]{{2.f / 400, 0, 0, -1}, {0, -2.f / 240, 0, 1},
                              {0, 0, 1, 0}, {0, 0, 0, 1}};
constexpr float tile[4][4]{{2.f / 128, 0, 0, -1}, {0, -2.f / 128, 0, 1},
                            {0, 0, 1, 0}, {0, 0, 0, 1}};

gx::PlainVertex point(float x, float y, u32 color) {
    return {x, y, -.5f, {u8(color >> 16), u8(color >> 8), u8(color), 255}};
}

void band(float left, float right, float top, float bottom, u32 high, u32 low) {
    auto* v = gx::quads<gx::PlainVertex>(&ink, gx::eye());
    v[0] = point(left, top, high);
    v[1] = point(right, top, high);
    v[2] = point(right, bottom, low);
    v[3] = point(left, bottom, low);
}

void peak(float x, float y, float width, float height, u32 a, u32 b) {
    auto* v = gx::quads<gx::PlainVertex>(&ink, gx::eye());
    v[0] = point(x, y - height, a);
    v[1] = point(x + width, y, b);
    v[2] = point(x - width, y, b);
    v[3] = v[0];
}

void fir(float x, float y, float scale) {
    band(x - 4 * scale, x + 4 * scale, y - 30 * scale, y, 0x102c46, 0x291d35);
    for (unsigned i = 0; i < 3; ++i) {
        peak(x, y - (15 + i * 19) * scale, (32 - i * 6) * scale, 48 * scale, 0x51b0ac, 0x09384a);
    }
}

void draw(bool shadows, bool glow) {
    gx::Hd style{};
    style.glow = glow ? 96 : 0;
    style.sky = 1.f;
    style.gain = glow ? .24f : 0;
    const auto plan = choose({shadows ? Shadows::Silhouettes : Shadows::None,
                              glow ? Lighting::Directional : Lighting::Material}, style);
    plan.apply();
    if (plan.silhouettes) {
        gx::silhouette(0);
        gx::flat(tile);
        fir(64, 126, 1.2f);
        gx::picture();
    }
    gx::flat(screen);
    band(0, 400, 0, 142, 0x563780, 0xff9b67);
    for (int y = -30; y < 30; ++y) {
        const float w = std::sqrt(float(900 - y * y));
        band(265 - w, 265 + w, 87 + y, 88 + y, 0xffecb3, 0xffecb3);
    }
    peak(92, 145, 132, 89, 0x9787c9, 0x513674);
    peak(192, 145, 84, 48, 0xc980a0, 0x664178);
    peak(385, 145, 120, 75, 0x985384, 0x582c59);
    band(0, 400, 142, 240, 0xaacfea, 0x628ab9);
    if (plan.silhouettes) {
        auto s = surface(shadow, pixels(Over, NoDepth));
        s.image[0] = gx::silhouettes();
        const auto* kept = gx::keepSurface(s);
        for (float x : {96.f, 190.f, 343.f}) {
            auto* v = gx::quads(kept, gx::eye());
            for (unsigned i = 0; i < 4; ++i) {
                const bool right = i == 1 || i == 2, near = i < 2;
                const auto uv = gx::atlas::uv(0, right, near);
                v[i] = {x + (right ? 47 : -47) + (near ? 0 : (x - 265) * .35f),
                        near ? 177.f : 235.f, -.5f, uv.s, uv.t, {32, 30, 86, 150}};
            }
        }
    }
    fir(96, 178, 1.25f);
    fir(190, 178, .78f);
    fir(343, 178, 1.f);
    gx::brighten(glow);
}

void report(const char* line) {
    std::printf("  %.34s\n", line);
}

bool check(gx::Profile profile, const char* name, u16* out) {
    if (!gx::start(profile, report)) return false;
    bool ok = !gx::start(profile, report) && (profile != gx::Profile::Compact || !gx::hdReady());
    for (int i = 0; i < 2; ++i) {
        gx::beginStep(i ? 2 : 1);
        if (!gx::inStep()) {
            ok = false;
            break;
        }
        draw(true, false);
        gx::readPicture(out);
        gx::endStep();
        gx::finish();
        const auto pixel = [&](unsigned x, unsigned y) { return out[x * 240 + 239 - y]; };
        // PICA interpolation can shift a boundary color by one green level.
        const auto sun = pixel(265, 87);
        ok &= (sun == 0xff76 || sun == 0xff56) && pixel(12, 80) != pixel(12, 200);
        ok &= pixel(183, 200) != pixel(220, 200);
    }
    ok &= gx::prepareSuspend() && !gx::numbers().lost && !gx::stopped();
    std::printf("  %-11s %s  %04X  %04X/%04X\n", name, ok ? "PASS" : "FAIL",
                out[265 * 240 + 152], out[183 * 240 + 39], out[220 * 240 + 39]);
    gx::stop();
    return ok && !gx::stopped();
}
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    consoleInit(GFX_BOTTOM, nullptr);
    std::puts("\n  CITROGX 1.1   /   NIGHTFALL\n");
    auto* buffer = static_cast<u16*>(linearMemAlign(400 * 240 * 2, 128));
    bool ok = buffer && check(gx::Profile::Compact, "Compact", buffer);
    if (buffer) ok &= check(gx::Profile::Automatic, "Automatic", buffer);
    if (buffer && !gx::stopped()) linearFree(buffer);
    bool started = gx::start(gx::Profile::Automatic, report);
    std::printf("\n  Restart       %s\n  Enhanced      %s\n", ok && started ? "PASS" : "FAIL",
                gx::hdReady() ? "available" : "compact fallback");
    std::puts("\n  A   Toggle shadow atlas\n  B   Toggle glow\n  START   Exit");
    bool shadows = true, glow = false;
    while (aptMainLoop()) {
        hidScanInput();
        const auto keys = hidKeysDown();
        if (keys & KEY_START) break;
        if (keys & KEY_A) shadows = !shadows;
        if (keys & KEY_B) glow = !glow;
        if (started && !gx::stopped()) {
            gx::beginStep(1);
            draw(shadows, glow);
            gx::endStep();
        }
        gspWaitForVBlank();
    }
    if (started) gx::stop();
    gfxExit();
    return ok && started ? 0 : 1;
}
