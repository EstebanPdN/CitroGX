// Paired LCD output, including the edges of the shorter, rotated target.
#include <citrogx/hand.hpp>
#include <citrogx/cadence.hpp>
#include <citrogx/n64.hpp>
#include "device.hpp"
#include "picture.hpp"
#include <3ds.h>
#include <cstdio>
#include <vector>

namespace gx = citrogx;
namespace host = gx::host;
using gx::Screen;

#define CHECK(x)                                                                                       \
    do {                                                                                               \
        if (!(x)) {                                                                                    \
            std::fprintf(stderr, "%d: %s failed\n", __LINE__, #x);                                     \
            return 1;                                                                                  \
        }                                                                                              \
    } while (false)

namespace {
void solid(unsigned red, unsigned green, unsigned blue) {
    using namespace gx::hand;
    static constexpr auto flat = look({{keep(Raster), keep(Raster)}});
    static constexpr auto paint = surface(flat, pixels(Opaque, NoDepth));
    auto* v = gx::quads<gx::PlainVertex>(&paint, gx::eye());
    for (int i = 0; i < 4; ++i) {
        v[i] = {i == 1 || i == 2 ? 1.f : -1.f,
                i < 2 ? 1.f : -1.f,
                -.5f,
                {std::uint8_t(red), std::uint8_t(green), std::uint8_t(blue), 255}};
    }
}
} // namespace

int main() {
    std::vector<std::uint8_t> bottom(gx::kBottomCaptureBytes + 1, 0x5a);
    CHECK(!gx::selectScreen(Screen::Bottom));
    CHECK(gx::start());
    CHECK(!gx::startDual());
    gx::beginStep(1);
    CHECK(!gx::selectScreen(Screen::Bottom));
    gx::clearColor(0x0000ffff);
    gx::endStep();
    gx::finish();
    CHECK(!gx::captureBottom(bottom.data()));
    CHECK(host::lcd().at(399, 239)[2] == 255);
    gx::stop();

    // Leave room for one LCD but force a failure during the dual allocation.
    auto* a = vramAllocAt(1024 * 1024, VRAM_ALLOC_A);
    auto* b = vramAllocAt(1024 * 1024, VRAM_ALLOC_B);
    CHECK(a && b);
    const auto free = vramSpaceFree();
    CHECK(!gx::startDual());
    CHECK(vramSpaceFree() == free);
    vramFree(a);
    vramFree(b);
    CHECK(gx::startDual(nullptr, true));
    CHECK(!gx::captureBottom(bottom.data()));
    gx::beginStep(2);
    gx::clearColor(0x0000ffff);
    CHECK(gx::selectScreen(Screen::Bottom));
    gx::clearColor(0x00ff00ff);
    CHECK(!gx::selectScreen(static_cast<Screen>(99)));
    gx::scissor(315, -3, 100, 9);
    solid(255, 0, 0);
    void* mark = gx::mark();
    CHECK(gx::selectScreen(Screen::Top));
    solid(255, 255, 255);
    gx::rewind(mark);
    constexpr float identity[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    gx::flat(identity);
    gx::viewport(0, 0, 320, 240);
    gx::scissor(0, 239, 1, 10);
    solid(255, 255, 0);
    CHECK(gx::selectScreen(Screen::Top));
    gx::scissor(399, 239, 1, 1);
    solid(255, 0, 255);
    gx::endStep();
    gx::finish();
    CHECK(gx::numbers().pictures == 2);
    CHECK(gx::captureBottom(bottom.data()));
    CHECK(!gx::captureBottom(nullptr));
    CHECK(bottom.back() == 0x5a);
    const auto color = [&](unsigned x, unsigned y) {
        const auto* p = bottom.data() + ((239 - y) * 320 + x) * 3;
        return (unsigned(p[2]) << 16) | (unsigned(p[1]) << 8) | p[0];
    };
    CHECK(color(319, 0) == 0xff0000);
    CHECK(color(315, 5) == 0xff0000);
    CHECK(color(314, 5) == 0x00ff00);
    CHECK(color(319, 6) == 0x00ff00);
    CHECK(color(0, 239) == 0xffff00);
    const auto top = host::lcd();
    CHECK(top.at(399, 239)[0] == 255 && top.at(399, 239)[2] == 255);
    CHECK(top.at(319, 0)[0] == 0 && top.at(319, 0)[2] == 255);

    gx::beginStep(0);
    CHECK(gx::selectScreen(Screen::Bottom));
    gx::clearColor(0xffffffff);
    gx::endStep();
    gx::finish();
    CHECK(gx::numbers().pictures == 2);
    CHECK(gx::captureBottom(bottom.data()) && color(319, 0) == 0xff0000);

    // Wrap the LCD ring more than once. Each step starts on top.
    for (unsigned i = 1; i <= 8; ++i) {
        gx::beginStep(1);
        gx::clearColor(i << 24 | 255);
        CHECK(gx::selectScreen(Screen::Bottom));
        gx::clearColor(i << 8 | 255);
        gx::endStep();
    }
    gx::finish();
    CHECK(gx::numbers().pictures == 10);
    CHECK(host::lcd().at(0, 0)[0] == 8);
    CHECK(gx::captureBottom(bottom.data()) && color(319, 0) == 8);
    // The same camera slot follows two opposite paths. Matching by distance
    // across LCDs would incorrectly reuse the other camera's final position.
    auto scene = [](float offset) {
        using namespace gx::hand;
        constexpr float view[4][4]{
            {2.f / 320, 0, 0, -1}, {0, -2.f / 240, 0, 1}, {0, 0, .01f, 0}, {0, 0, 0, 1}};
        gx::camera(gx::Slot::Scene, {{{1, 0, 0, offset}, {0, 1, 0, 0}, {0, 0, 1, -10}}}, view);
        static constexpr auto color = look({{keep(Raster), keep(Raster)}});
        static constexpr auto paint = surface(color, pixels(Opaque, NoDepth));
        auto* v = gx::quads<gx::PlainVertex>(&paint, gx::world());
        for (int i = 0; i < 4; ++i) {
            v[i] = {i == 1 || i == 2 ? 110.f : 100.f, i < 2 ? 20.f : 30.f, 0, {255, 255, 255, 255}};
        }
    };
    for (int step = 0; step < 2; ++step) {
        gx::beginStep(2);
        scene(step ? 20 : 0);
        CHECK(gx::selectScreen(Screen::Bottom));
        scene(step ? 0 : 20);
        gx::endStep();
    }
    gx::finish();
    CHECK(gx::awaitLatest());
    CHECK(gx::device::capture(bottom.data(), true, true));
    CHECK(color(115, 25) == 0xffffff && color(105, 25) == 0);
    CHECK(gx::captureBottom(bottom.data()));
    CHECK(color(105, 25) == 0xffffff && color(115, 25) == 0);

    // Read the lower buffer before changing targets. An out-of-range
    // mark request must not write beyond the last column.
    constexpr unsigned count = 320 * 240;
    auto* rgb = static_cast<gx::u16*>(gx::device::linear((count + 64) * 2, 128));
    auto* marks = static_cast<gx::u32*>(gx::device::linear(8 * gx::kMarksColumn * 4, 128));
    CHECK(rgb && marks);
    rgb[count] = 0xa55a;
    gx::beginStep(1);
    const auto topDepth = gx::askDepth(10, 10);
    gx::silhouette(0);
    CHECK(!gx::selectScreen(Screen::Bottom));
    gx::picture();
    CHECK(gx::selectScreen(Screen::Bottom));
    gx::clearColor(0xff0000ff);
    gx::readPicture(rgb);
    {
        using namespace gx::hand;
        static constexpr auto flat = look({{keep(Raster), keep(Raster)}});
        static constexpr auto markedInk =
            marked(surface(flat, pixels(Opaque, Opaque, {gx::native::Compare::Always, true})),
                   gx::Marks::Number, 37);
        auto* v = gx::quads<gx::PlainVertex>(&markedInk, gx::eye());
        for (int i = 0; i < 4; ++i) {
            v[i] = {i == 1 || i == 2 ? 1.f : -1.f, i < 2 ? 1.f : -1.f, -.5f, {0, 0, 255, 255}};
        }
    }
    const auto lowerDepth = gx::askDepth(319, 10);
    gx::readMarks(marks, 312, 8);
    gx::readMarks(marks, 320, 8);
    CHECK(gx::selectScreen(Screen::Top));
    gx::endStep();
    gx::finish();
    CHECK(rgb[0] == 0xf800 && rgb[count - 1] == 0xf800 && rgb[count] == 0xa55a);
    CHECK(gx::markAt(marks, 7, 10) == 37);
    gx::u32 depth = 0;
    CHECK(gx::depthAnswer(topDepth, depth) && depth == 0xffffff);
    CHECK(gx::depthAnswer(lowerDepth, depth) && depth >= 0x7fffff && depth <= 0x800001);
    gx::device::releaseLinear(rgb);
    gx::device::releaseLinear(marks);
    CHECK(!gx::numbers().lost && !gx::stopped());
    CHECK(host::gpu()->missing().empty() && host::gpu()->broken().empty());

    // Layer cells and the two physical LCDs have separate target lifetimes.
    CHECK(gx::captureBottom(bottom.data()));
    const auto displayed = bottom;
    const auto visible = gx::numbers().pictures;
    gx::beginStep(1);
    CHECK(!gx::lowerScreen());
    gx::keepUpper(); // No effect on a paired session.
    CHECK(gx::beginLayer(0));
    CHECK(!gx::selectScreen(Screen::Bottom));
    gx::picture();
    CHECK(gx::selectScreen(Screen::Bottom));
    CHECK(!gx::beginLayer(1));
    gx::clearColor(0x205080ff);
    CHECK(gx::endOffscreenStep());
    gx::finish();
    CHECK(gx::awaitLatest());
    CHECK(gx::numbers().pictures == visible);
    CHECK(gx::captureBottom(bottom.data()) && bottom == displayed);
    gx::stop();
    CHECK(!gx::captureBottom(bottom.data()));
    CHECK(gx::start());
    gx::beginStep(1);
    CHECK(!gx::selectScreen(Screen::Bottom));
    gx::endStep();
    gx::finish();
    gx::stop();
    CHECK(gx::startDual());
    gx::beginStep(1);
    gx::endStep();
    gx::finish();
    CHECK(gx::captureBottom(bottom.data()) && color(319, 0) == 0);
    gx::stop();

    // N64 reuses the upper target for a lower RGB565 transfer and has no Sharp plane.
    CHECK(gx::n64::start());
    gx::beginStep(1);
    CHECK(!gx::planeImage() && !gx::planeRows(0, 8));
    gx::clearColor(0x0000ffff);
    gx::endStep();
    gx::finish();
    CHECK(gx::awaitLatest());
    const auto initial = gx::numbers().pictures;
    gx::beginStep(1);
    CHECK(gx::lowerScreen());
    CHECK(!gx::selectScreen(Screen::Top) && !gx::beginLayer(0));
    CHECK(gx::askDepth(8, 8) == ~0u);
    gx::clearColor(0x00ff00ff);
    CHECK(!gx::endOffscreenStep());
    gx::upperScreen();
    gx::keepUpper();
    gx::endStep();
    gx::finish();
    CHECK(gx::awaitLatest() && gx::numbers().pictures == initial);
    CHECK(gx::lowerPicture() && gx::lowerPicture()[319 * 240 + 239] == 0x07e0);
    CHECK(host::lcd().at(199, 119)[2] == 255);
    gx::beginStep(2);
    gx::dropStep();
    gx::finish();
    CHECK(gx::awaitLatest() && !gx::numbers().lost && !gx::stopped());
    gx::stop();
}
