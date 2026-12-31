// The top LCD shows an orbit from the side. The touch screen shows it from above.
#include <citrogx/hand.hpp>
#include <3ds.h>
#include <array>
#include <cmath>

namespace {
namespace gx = citrogx;
using namespace gx::hand;
constexpr auto colors = look({{keep(Raster), keep(Raster)}});
constexpr auto ink = surface(colors, pixels(Opaque, NoDepth));
constexpr float turn = 6.2831853f;

struct Point {
    float x, y;
};
gx::PlainVertex vertex(Point p, u32 rgb) {
    return {p.x, p.y, -0.5f, {u8(rgb >> 16), u8(rgb >> 8), u8(rgb), 255}};
}
void box(float x, float y, float w, float h, u32 rgb) {
    auto* v = gx::quads<gx::PlainVertex>(&ink, gx::eye());
    v[0] = vertex({x, y}, rgb);
    v[1] = vertex({x + w, y}, rgb);
    v[2] = vertex({x + w, y + h}, rgb);
    v[3] = vertex({x, y + h}, rgb);
}

// A zero inner radius gives a disk. Draw the back and front halves in separate passes.
void arc(Point center, float outer, float inner, float tilt, u32 rim, u32 core, int start = 0,
         int end = 64) {
    auto* v = gx::quads<gx::PlainVertex>(&ink, gx::eye(), end - start);
    static const auto circle = [] {
        std::array<Point, 65> points{};
        for (int i = 0; i <= 64; ++i) {
            points[i] = {std::cos(turn * i / 64), std::sin(turn * i / 64)};
        }
        return points;
    }();
    auto point = [&](float radius, int i) {
        const float x = radius * circle[i].x, y = radius * tilt * circle[i].y;
        return Point{center.x + x + .25f * y, center.y + y - .25f * x};
    };
    for (int i = start; i < end; ++i, v += 4) {
        v[0] = vertex(point(outer, i), rim);
        v[1] = vertex(point(outer, i + 1), rim);
        v[2] = vertex(point(inner, i + 1), core);
        v[3] = vertex(point(inner, i), core);
    }
}
void pixelsOn(float width) {
    const float view[4][4]{{2 / width, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {}, {0, 0, 0, 1}};
    gx::flat(view);
}
void scene(float angle, bool paused) {
    pixelsOn(400);
    gx::clearColor(0x0c102aff);
    for (int i = 1; i < 85; ++i) {
        const float size = i % 5 ? 1 : 2;
        box(i * 73 % 400, i * i * 37 % 239, size, size, i % 3 ? 0x7484b1 : 0xebf4ff);
    }
    constexpr Point center{200, 120};
    const float x = std::cos(angle), y = std::sin(angle);
    const Point moon{200 + 165 * x + 19 * y, 120 + 76 * y - 41.25f * x};
    const auto satellite = [&] { arc(moon, 12, 0, 1, 0x29bcb7, 0xb9ffea); };
    arc(center, 165, 164, 76.f / 165, 0x45517e, 0x45517e);
    arc(center, 77, 0, 1, 0x0c102a, 0x6f3666);
    if (y < 0) {
        satellite();
    }
    arc(center, 104, 88, .27f, 0xb75855, 0xe69a79, 32, 64);
    arc(center, 112, 109, .27f, 0xa0505c, 0xa0505c, 32, 64);
    arc(center, 58, 0, 1, 0xdf5061, 0xffce80);
    arc({185, 96}, 23, 0, 1, 0xff9b65, 0xffe497);
    arc(center, 104, 88, .27f, 0xff9964, 0xffe2ab, 0, 32);
    arc(center, 112, 109, .27f, 0xf78275, 0xf78275, 0, 32);
    if (y >= 0) {
        satellite();
    }

    if (!gx::selectScreen(gx::Screen::Bottom)) {
        return;
    }
    pixelsOn(320);
    gx::clearColor(0x071c2cff);
    for (int i = 0; i < 320; i += 20) {
        box(i, 0, 1, 240, 0x0d3040);
    }
    for (int i = 0; i < 240; i += 20) {
        box(0, i, 320, 1, 0x0d3040);
    }
    for (int r = 30; r <= 90; r += 30) {
        arc({160, 120}, r, r - 1, 1, 0x217081, 0x217081);
    }
    arc({160, 120}, 12, 0, 1, 0xe95660, 0xffdb81);
    for (int i = 1; i < 15; ++i) {
        box(158 + 6 * i * x, 118 + 6 * i * y, 4, 4, 0x27848b);
    }
    const Point dot{160 + 93 * x, 120 + 93 * y};
    arc(dot, 13, 11, 1, 0x65f8d1, 0x65f8d1);
    arc(dot, 7, 0, 1, 0x65f8d1, 0xffffff);
    if (paused) {
        box(16, 16, 5, 16, 0xffdc89);
        box(25, 16, 5, 16, 0xffdc89);
    }
}
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_BGR8_OES, false);
    if (!gx::startDual()) {
        gfxExit();
        return 1;
    }
    bool paused = false;
    float angle = 0;
    while (aptMainLoop() && !gx::stopped()) {
        hidScanInput();
        const auto keys = hidKeysDown();
        if (keys & KEY_START) {
            break;
        }
        if (keys & KEY_A) {
            paused = !paused;
        }
#ifdef __3DS__
        if (hidKeysHeld() & KEY_TOUCH) {
            touchPosition p;
            hidTouchRead(&p);
            angle = std::atan2(float(p.py) - 120, float(p.px) - 160);
            paused = true;
        }
#endif
        const auto next = gx::refreshes() + 1;
        gx::beginStep(1);
        if (gx::stopped()) {
            break;
        }
        scene(angle, paused);
        gx::endStep();
        if (!paused) {
            angle = std::fmod(angle + turn / 360, turn);
        }
        gx::waitRefresh(next);
    }
    gx::stop();
    gfxExit();
    return gx::stopped() ? 1 : 0;
}
