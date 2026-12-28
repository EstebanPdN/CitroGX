// Draw with the whole engine on the software PICA200. Check the pixels of the pictures.
#include <citrogx/hand.hpp>
#include <citrogx/post.hpp>
#include <citrogx/render.hpp>

#include "device.hpp"
#include "picture.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

namespace {
namespace gx = citrogx;
namespace host = citrogx::host;
namespace native = citrogx::native;
using namespace citrogx::hand;

#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            std::fprintf(stderr, "%s:%d: %s failed\n", __func__, __LINE__, #condition);                \
            return false;                                                                              \
        }                                                                                              \
    } while (false)

using Rgba = std::array<std::uint8_t, 4>;

Rgba at(const host::Picture& p, unsigned x, unsigned y) {
    const auto* c = p.at(x, y);
    return {c[0], c[1], c[2], c[3]};
}
// The buffer that the draws write. It has alpha, unlike the LCD.
host::Picture screen() {
    return host::buffer(gx::device::screen().color, 400, 240, 0, 256);
}

// ---- Scenes ----

constexpr native::Look kFlat = look({{keep(Raster), keep(Raster)}});

void whole() {
    gx::viewport(0, 0, 400, 240);
    gx::scissor(0, 0, 400, 240);
}
// Use pixels from the top left. Depth goes from 0 (far) to 1 (near).
void pixelView() {
    static constexpr float projection[4][4]{
        {2 / 400.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1}, {0, 0, -1, 0}, {0, 0, 0, 1}};
    whole();
    gx::flat(projection);
}
// Look along negative Z from the origin. The near distance is 1.
void eyeView(float focal = 1.5f) {
    constexpr float nearest = 1, farthest = 4096, k = nearest / (nearest - farthest);
    const float projection[4][4]{
        {focal * 240 / 400, 0, 0, 0}, {0, focal, 0, 0}, {0, 0, k, k * farthest}, {0, 0, -1, 0}};
    whole();
    gx::camera(gx::Slot::Scene, {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}}, projection);
}

void rectangle(const gx::Surface& s, float x, float y, float width, float height, float depth,
               Rgba color, float s0 = 0, float t0 = 0, float s1 = 1, float t1 = 1) {
    auto* v = gx::quads(gx::keepSurface(s), gx::eye());
    if (!v) {
        return;
    }
    v[0] = {x, y, depth, s0, t0, {}};
    v[1] = {x + width, y, depth, s1, t0, {}};
    v[2] = {x + width, y + height, depth, s1, t1, {}};
    v[3] = {x, y + height, depth, s0, t1, {}};
    for (unsigned i = 0; i < 4; ++i) {
        std::copy(color.begin(), color.end(), v[i].color);
    }
}

struct Point {
    float x, y, z;
};
void face(const gx::Surface& s, Point a, Point b, Point c, Point d, Rgba color) {
    auto* v = gx::quads<gx::PlainVertex>(gx::keepSurface(s), gx::eye());
    if (!v) {
        return;
    }
    const Point points[4]{a, b, c, d};
    for (unsigned i = 0; i < 4; ++i) {
        v[i] = {points[i].x, points[i].y, points[i].z, {color[0], color[1], color[2], color[3]}};
    }
}

// ---- Numbers ----

// Draw one cell for each pair of bytes. The material reads them from C0 and C1.
template <class Expected> bool combines(const native::Look& material, Expected&& expected) {
    constexpr unsigned kCell = 8, kAcross = 400 / kCell, kDown = 240 / kCell;
    const auto one = [](unsigned i) { return std::uint8_t(i * 37 % 256); };
    const auto two = [](unsigned i) { return std::uint8_t(i * 101 % 256); };
    const auto p = host::draw([&] {
        pixelView();
        for (unsigned i = 0; i < kAcross * kDown; ++i) {
            gx::Surface s = surface(material, pixels(Opaque, NoDepth));
            std::fill_n(s.colors.color[0], 4, std::int16_t(one(i)));
            std::fill_n(s.colors.color[1], 4, std::int16_t(two(i)));
            rectangle(s, float(i % kAcross * kCell), float(i / kAcross * kCell), kCell, kCell, 0.5f,
                      {});
        }
    });
    CHECK(p && gx::numbers().lost == 0);
    for (unsigned i = 0; i < kAcross * kDown; ++i) {
        const auto c = at(p, i % kAcross * kCell + 1, i / kAcross * kCell + 1);
        const unsigned e = expected(one(i), two(i));
        if (c[0] != e || c[2] != e) {
            std::fprintf(stderr, "%u and %u give %u, not %u\n", one(i), two(i), c[0], e);
            return false;
        }
    }
    return true;
}

bool combinerRoundsEachProductToNearest() {
    static constexpr auto product = look({{keep(Fixed), keep(Fixed), C0}, //
                                          {times(Before, Fixed), keep(Fixed), C1}});
    CHECK(combines(product, [](unsigned a, unsigned b) { return (a * b + 127) / 255; }));
    static constexpr auto doubledProduct =
        look({{keep(Fixed), keep(Fixed), C0}, {doubled(times(Before, Fixed)), keep(Fixed), C1}});
    CHECK(combines(doubledProduct,
                   [](unsigned a, unsigned b) { return std::min(2 * ((a * b + 127) / 255), 255u); }));
    static constexpr auto sum =
        look({{keep(Fixed), keep(Fixed), C0}, {timesAdd(Before, Fixed, Before), keep(Fixed), C1}});
    CHECK(
        combines(sum, [](unsigned a, unsigned b) { return std::min((a * b + 127) / 255 + a, 255u); }));
    return true;
}

bool combinerClampsAfterEachStage() {
    // 255 + b clamps to 255 before the subtraction.
    static constexpr auto clamped = look({{keep(Fixed), keep(Fixed), Full},
                                          {add(Before, Fixed), keep(Fixed), C1},
                                          {subtract(Before, Fixed), keep(Fixed), C0}});
    CHECK(combines(clamped, [](unsigned a, unsigned) { return 255 - a; }));
    static constexpr auto negative =
        look({{keep(Fixed), keep(Fixed), C0}, {subtract(Before, Fixed), keep(Fixed), C1}});
    CHECK(combines(negative, [](unsigned a, unsigned b) { return a > b ? a - b : 0; }));
    return true;
}

bool filterUsesSixBitWeights() {
    // Two texels across 128 pixels: 0 on the left, 255 on the right.
    const auto p = host::draw([] {
        pixelView();
        auto* image = gx::keepImage(native::PixelFormat::L8, 3, 3);
        if (!image) {
            return;
        }
        image->minFilter = image->magFilter = 1;
        auto* texels = static_cast<std::uint8_t*>(gx::pixelsOf(image));
        for (unsigned y = 0; y < 8; ++y) {
            for (unsigned x = 0; x < 8; ++x) {
                texels[native::texelIndex(x, y, 8)] = x < 4 ? 0 : 255;
            }
        }
        static constexpr auto material = look({{keep(Image0), keep(Image0)}});
        gx::Surface s = surface(material, pixels(Opaque, NoDepth));
        s.image[0] = image;
        // One texel covers 128 pixels. The edge between the texel centers starts at pixel 64.
        rectangle(s, 0, 0, 256, 16, 0.5f, {}, 3 / 8.f, 0, 5 / 8.f, 1);
    });
    CHECK(p);
    for (unsigned x = 0; x < 256; ++x) {
        const float place = (float(x) + 0.5f) / 128 - 0.5f; // Texel centers at 0 and 1.
        const int part = std::clamp(int(std::floor(place * 64)), 0, 64);
        const int expected = part < 64 ? 255 * part >> 6 : 255;
        CHECK(std::abs(int(at(p, x, 8)[0]) - expected) <= 4); // One step of the weight.
        if (x) {
            CHECK(at(p, x, 8)[0] >= at(p, x - 1, 8)[0]);
        }
    }
    CHECK(at(p, 10, 8)[0] == 0 && at(p, 250, 8)[0] == 255);
    CHECK(at(p, 128, 8)[0] == 255 * 32 >> 6);
    return true;
}

// Fill one 8 x 8 texture with the same block of bytes. Return the color that the screen gets.
Rgba sampled(native::PixelFormat format, std::initializer_list<std::uint8_t> block) {
    host::draw([&] {
        pixelView();
        auto* image = gx::keepImage(format, 3, 3);
        if (!image) {
            return;
        }
        auto* bytes = static_cast<std::uint8_t*>(gx::pixelsOf(image));
        for (std::size_t i = 0; i < 8 * native::bitsPerPixel(format); ++i) {
            bytes[i] = block.begin()[i % block.size()];
        }
        static constexpr auto material = look({{keep(Image0), keep(Image0)}});
        gx::Surface s = surface(material, pixels(Opaque, Opaque, NoDepth));
        s.image[0] = image;
        rectangle(s, 0, 0, 8, 8, 0.5f, {});
    });
    return at(screen(), 4, 4);
}

bool everyTextureFormatDecodes() {
    using F = native::PixelFormat;
    CHECK(sampled(F::RGBA8, {0x11, 0x22, 0x33, 0x44}) == (Rgba{0x44, 0x33, 0x22, 0x11}));
    CHECK(sampled(F::RGB8, {0x22, 0x33, 0x44}) == (Rgba{0x44, 0x33, 0x22, 255}));
    // Short channels repeat their high bits: 5-bit 16 is 132 and 6-bit 32 is 130.
    CHECK(sampled(F::RGBA5551, {0x21, 0x84}) == (Rgba{132, 132, 132, 255}));
    CHECK(sampled(F::RGB565, {0x10, 0x84}) == (Rgba{132, 130, 132, 255}));
    CHECK(sampled(F::RGBA4, {0x21, 0x43}) == (Rgba{0x44, 0x33, 0x22, 0x11}));
    CHECK(sampled(F::LA8, {0x55, 0x66}) == (Rgba{0x66, 0x66, 0x66, 0x55}));
    CHECK(sampled(F::HILO8, {0x55, 0x66}) == (Rgba{0x66, 0x55, 0, 255}));
    CHECK(sampled(F::L8, {0x77}) == (Rgba{0x77, 0x77, 0x77, 0x77})); // The engine reads L as alpha.
    CHECK(sampled(F::A8, {0x77}) == (Rgba{0, 0, 0, 0x77}));
    CHECK(sampled(F::LA4, {0x95}) == (Rgba{0x99, 0x99, 0x99, 0x55}));
    CHECK(sampled(F::L4, {0x99}) == (Rgba{0x99, 0x99, 0x99, 0x99}));
    CHECK(sampled(F::A4, {0x99}) == (Rgba{0, 0, 0, 0x99}));
    // ETC1: both halves use color (8, 4, 2) * 17 and table 0. Index 0 of each texel adds 2.
    CHECK(sampled(F::ETC1, {0, 0, 0, 0, 0, 0x22, 0x44, 0x88}) == (Rgba{138, 70, 36, 255}));
    CHECK(sampled(F::ETC1A4, {0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0xBB, 0, 0, 0, 0, 0, 0x22, 0x44,
                              0x88}) == (Rgba{138, 70, 36, 0xBB}));
    return true;
}

// ---- Tests of a pixel ----

bool nearSurfacesHideFarSurfaces() {
    const gx::Surface s = surface(kFlat, pixels(Opaque, DepthWritten));
    const auto p = host::draw([&] {
        pixelView();
        rectangle(s, 0, 0, 100, 100, 0.8f, {255, 0, 0, 255});
        rectangle(s, 50, 0, 100, 100, 0.4f, {0, 255, 0, 255});
        rectangle(s, 0, 50, 200, 20, 0.9f, {0, 0, 255, 255});
    });
    CHECK(p && at(p, 25, 25) == (Rgba{255, 0, 0, 255}) && at(p, 75, 25) == (Rgba{255, 0, 0, 255}));
    CHECK(at(p, 125, 25) == (Rgba{0, 255, 0, 255}) && at(p, 75, 60) == (Rgba{0, 0, 255, 255}));
    return true;
}

bool blendsReadTheScreen() {
    const auto p = host::draw([] {
        pixelView();
        rectangle(surface(kFlat, pixels(Opaque, NoDepth)), 0, 0, 90, 10, 0.5f, {200, 100, 50, 255});
        rectangle(surface(kFlat, pixels(Over, NoDepth)), 0, 0, 30, 10, 0.5f, {0, 0, 0, 102});
        rectangle(surface(kFlat, pixels(Added, NoDepth)), 30, 0, 30, 10, 0.5f, {100, 100, 100, 0});
        rectangle(surface(kFlat, pixels(Multiplied, NoDepth)), 60, 0, 30, 10, 0.5f, {51, 255, 0, 0});
    });
    CHECK(p && at(p, 15, 5) == (Rgba{120, 60, 30, 255}));
    CHECK(at(p, 45, 5) == (Rgba{255, 200, 150, 255}));
    CHECK(at(p, 75, 5) == (Rgba{40, 100, 0, 255}));
    return true;
}

bool marksLimitLaterDraws() {
    const gx::Surface plain = surface(kFlat, pixels(Opaque, NoDepth));
    const auto p = host::draw([&] {
        pixelView();
        rectangle(marked(plain, gx::Marks::Set, 3), 0, 0, 40, 40, 0.5f, {10, 10, 10, 255});
        rectangle(marked(plain, gx::Marks::Where), 0, 0, 80, 80, 0.5f, {20, 20, 20, 255});
        rectangle(marked(plain, gx::Marks::Clear, 3), 0, 0, 20, 80, 0.5f, {30, 30, 30, 255});
        rectangle(marked(plain, gx::Marks::Where), 0, 0, 80, 80, 0.5f, {40, 40, 40, 255});
    });
    CHECK(p && at(p, 10, 10)[0] == 30 && at(p, 30, 10)[0] == 40);
    CHECK(at(p, 60, 10)[0] == 0 && at(p, 10, 60)[0] == 0);
    return true;
}

bool scissorAndClipKeepTheEdges() {
    const gx::Surface s = surface(kFlat, pixels(Opaque, NoDepth));
    const auto p = host::draw([&] {
        pixelView();
        gx::scissor(100, 50, 30, 20);
        rectangle(s, -1000, -1000, 3000, 3000, 0.5f, {255, 255, 255, 255});
    });
    unsigned count = 0;
    for (unsigned y = 0; p && y < 240; ++y) {
        for (unsigned x = 0; x < 400; ++x) {
            const bool inside = x >= 100 && x < 130 && y >= 50 && y < 70;
            CHECK((at(p, x, y)[0] == 255) == inside);
            count += inside;
        }
    }
    CHECK(count == 600);
    return true;
}

// ---- Frames ----

bool fogFollowsTheDistance() {
    static constexpr auto material = fogged(look({{keep(Raster), keep(Raster)}}));
    gx::Surface s = surface(material, pixels(Opaque, NoDepth));
    s.colors.fog[2] = 255;
    s.fogStart = 100, s.fogEnd = 300;
    const auto p = host::draw([&] {
        eyeView();
        const float z[]{-50, -150, -200, -250, -400};
        for (unsigned i = 0; i < 5; ++i) {
            gx::viewport(float(80 * i), 0, 80, 240);
            const float r = -z[i];
            face(s, {-r, -r, z[i]}, {r, -r, z[i]}, {r, r, z[i]}, {-r, r, z[i]}, {255, 0, 0, 255});
        }
    });
    CHECK(p);
    const int expected[]{0, 64, 128, 191, 255};
    for (unsigned i = 0; i < 5; ++i) {
        const auto c = at(p, 80 * i + 40, 120);
        CHECK(std::abs(int(c[2]) - expected[i]) <= 2 && std::abs(int(c[0]) - (255 - expected[i])) <= 2);
    }
    return true;
}

bool intermediatePicturesUseTheMiddlePose() {
    // A square with its right edge at x + 10, at distance 100.
    const auto scene = [](float before, float now) {
        struct Kept {
            gx::Matrix before, now;
            gx::Pose pose;
        };
        eyeView();
        auto* k = gx::keep<Kept>();
        auto* v = gx::vertices<gx::PlainVertex>(4);
        if (!k || !v) {
            return;
        }
        k->before = {{{1, 0, 0, before}, {0, 1, 0, 0}, {0, 0, 1, -100}}};
        k->now = {{{1, 0, 0, now}, {0, 1, 0, 0}, {0, 0, 1, -100}}};
        k->pose = {};
        k->pose.now = &k->now, k->pose.before = &k->before, k->pose.count = 1;
        const Point points[4]{{-10, -10, 0}, {10, -10, 0}, {10, 10, 0}, {-10, 10, 0}};
        for (unsigned i = 0; i < 4; ++i) {
            v[i] = {points[i].x, points[i].y, 0, {255, 255, 255, 255}};
        }
        gx::batch(gx::keepSurface(surface(kFlat, pixels(Opaque, NoDepth))), &k->pose,
                  gx::Primitive::Quads, v, 4);
    };
    host::draw([&] { scene(-40, -40); }); // Interpolation needs a camera in the step before.
    // The LCD keeps only the last picture. Read both edges from the first triangle of each one.
    // The target lies on its side: Y goes to the left of the screen.
    std::array<long, 2> edge{};
    unsigned triangles = 0;
    host::gpu()->onTriangle = [&](const pica::Vertex(&v)[3]) {
        if (triangles % 2 == 0 && triangles < 4) {
            float side = 1;
            for (const auto& corner : v) {
                side = std::min(side, corner.slot[1] / corner.slot[3]);
            }
            edge[triangles / 2] = std::lround(200 - 200 * side);
        }
        ++triangles;
    };
    host::draw([&] { scene(-40, 40); }, 2);
    host::gpu()->onTriangle = nullptr;
    // The focal length 1.5 gives 1.8 pixels per unit at distance 100.
    CHECK(triangles == 4 && edge[0] == 200 + 18 && edge[1] == 200 + 72 + 18);
    return true;
}

bool copiesHoldTheSceneBeforeTheDraw() {
    const gx::Surface solid = surface(kFlat, pixels(Opaque, NoDepth));
    static constexpr auto material = look({{keep(Image0), keep(Image0)}});
    static constexpr native::Image sharp = [] {
        native::Image t{};
        t.widthLog2 = 8, t.heightLog2 = 9, t.width = 256, t.height = 512;
        t.flags = native::ImageFrame, t.picture = std::uint8_t(gx::Copy::Sharp);
        t.data = 128;
        return t;
    }();
    const auto p = host::draw([&] {
        pixelView();
        rectangle(solid, 0, 0, 200, 240, 0.5f, {200, 40, 40, 255});
        rectangle(solid, 200, 0, 200, 240, 0.5f, {40, 40, 200, 255});
        gx::copyPicture(gx::Copy::Sharp, 0, 0, 400, 240);
        rectangle(solid, 0, 0, 400, 240, 0.5f, {0, 0, 0, 255});
        gx::Surface s = surface(material, pixels(Opaque, NoDepth));
        s.image[0] = &sharp;
        rectangle(s, 0, 0, 200, 120, 0.5f, {});
    });
    CHECK(p && at(p, 50, 60) == (Rgba{200, 40, 40, 255}) && at(p, 150, 60) == (Rgba{40, 40, 200, 255}));
    CHECK(at(p, 300, 60) == (Rgba{0, 0, 0, 255}));
    return true;
}

// ---- Bloom and corner shade ----

constexpr Rgba kWall{120, 120, 120, 0}, kFloor{140, 140, 140, 0};

// A floor 100 units below the eye and a wall at distance 400.
void room() {
    eyeView();
    const gx::Surface s = surface(kFlat, pixels(Opaque, DepthWritten));
    face(s, {-900, -100, -400}, {900, -100, -400}, {900, 900, -400}, {-900, 900, -400}, kWall);
    face(s, {-900, -100, -10}, {900, -100, -10}, {900, -100, -400}, {-900, -100, -400}, kFloor);
}
constexpr unsigned kEdge = 120 + 45; // The row where the wall meets the floor: 1.5 * 120 * 100 / 400.

bool postNeedsNoTargetsForLight() {
    CHECK(gx::postReady());
    const auto scene = [](bool post) {
        pixelView();
        const gx::Surface s = surface(kFlat, pixels(Opaque, Opaque, NoDepth));
        rectangle(s, 0, 0, 400, 240, 0.5f, {100, 60, 20, 0});
        rectangle(s, 0, 0, 200, 240, 0.5f, {100, 60, 20, 255});
        if (post) {
            gx::post({.light = true});
        }
    };
    const auto p = host::draw([&] { scene(true); });
    CHECK(p && at(p, 100, 100) == (Rgba{200, 120, 40, 255}) &&
          at(p, 300, 100) == (Rgba{100, 60, 20, 255}));
    CHECK(at(screen(), 100, 100)[3] == 0);
    return true;
}

bool bloomSpreadsOnlyBrightPixels() {
    const gx::Surface s = surface(kFlat, pixels(Opaque, NoDepth));
    const auto scene = [&](std::uint8_t light, bool post) {
        pixelView();
        rectangle(s, 0, 0, 400, 240, 0.5f, {40, 40, 40, 0});
        rectangle(s, 180, 100, 40, 40, 0.5f, {light, light, light, 0});
        if (post) {
            gx::post({.glow = 1, .threshold = 0.6f});
        }
    };
    const auto plain = host::draw([&] { scene(255, false); });
    const auto bright = host::draw([&] { scene(255, true); });
    const auto dim = host::draw([&] { scene(140, true); });
    const auto dimPlain = host::draw([&] { scene(140, false); });
    CHECK(plain && host::compare(dim, dimPlain).most == 0);
    // The light falls with the distance on all sides and does not reach the corners.
    const int near = at(bright, 230, 120)[0], middle = at(bright, 245, 120)[0],
              far = at(bright, 270, 120)[0];
    CHECK(near > middle && middle > far && near >= 60 && far >= 40);
    CHECK(at(bright, 5, 5) == at(plain, 5, 5));
    CHECK(std::abs(int(at(bright, 169, 120)[0]) - near) <= 4);
    CHECK(std::abs(int(at(bright, 200, 89)[0]) - int(at(bright, 200, 150)[0])) <= 4);
    return true;
}

bool shadeAppearsOnlyInCorners() {
    const auto plain = host::draw(room);
    const auto shaded = host::draw([] {
        room();
        gx::post({.corners = 1});
    });
    CHECK(plain && shaded);
    CHECK(at(plain, 200, kEdge - 4)[0] == kWall[0] && at(plain, 200, kEdge + 4)[0] == kFloor[0]);
    // Both sides of the corner get darker. The flat parts keep their color.
    CHECK(at(shaded, 200, kEdge - 2)[0] < kWall[0] - 6 &&
          at(shaded, 200, kEdge + 2)[0] < kFloor[0] - 6);
    for (unsigned y = 2; y < 238; ++y) {
        if (y + 16 < kEdge || y > kEdge + 16) {
            const int change = int(at(plain, 200, y)[0]) - int(at(shaded, 200, y)[0]);
            CHECK(change >= 0 && change <= 1);
        }
    }
    return true;
}

bool shadeIgnoresOtherObjects() {
    // A post at distance 200 stands in front of the wall at distance 400.
    const auto scene = [](bool post) {
        eyeView();
        const gx::Surface s = surface(kFlat, pixels(Opaque, DepthWritten));
        face(s, {-900, -900, -400}, {900, -900, -400}, {900, 900, -400}, {-900, 900, -400}, kWall);
        face(s, {-20, -900, -200}, {20, -900, -200}, {20, 900, -200}, {-20, 900, -200}, kFloor);
        if (post) {
            gx::post({.corners = 1});
        }
    };
    const auto plain = host::draw([&] { scene(false); });
    const auto shaded = host::draw([&] { scene(true); });
    CHECK(plain && host::compare(plain, shaded).most <= 2);
    return true;
}

} // namespace

int main() {
    if (!gx::start([](const char* line) { std::fputs(line, stderr); }, true)) {
        std::fputs("The engine did not start.\n", stderr);
        return 1;
    }
    unsigned failures = 0;
#define RUN(test)                                                                                      \
    do {                                                                                               \
        const bool passed = test();                                                                    \
        std::printf("%s %s\n", passed ? "PASS" : "FAIL", #test);                                       \
        failures += !passed;                                                                           \
    } while (false)
    RUN(combinerRoundsEachProductToNearest);
    RUN(combinerClampsAfterEachStage);
    RUN(filterUsesSixBitWeights);
    RUN(everyTextureFormatDecodes);
    RUN(nearSurfacesHideFarSurfaces);
    RUN(blendsReadTheScreen);
    RUN(marksLimitLaterDraws);
    RUN(scissorAndClipKeepTheEdges);
    RUN(fogFollowsTheDistance);
    RUN(intermediatePicturesUseTheMiddlePose);
    RUN(copiesHoldTheSceneBeforeTheDraw);
    RUN(postNeedsNoTargetsForLight);
    RUN(bloomSpreadsOnlyBrightPixels);
    RUN(shadeAppearsOnlyInCorners);
    RUN(shadeIgnoresOtherObjects);
    for (const auto& what : host::gpu()->missing()) {
        std::fprintf(stderr, "The software PICA200 has no %s.\n", what.c_str());
        ++failures;
    }
    gx::stop();
    return failures ? 1 : 0;
}
