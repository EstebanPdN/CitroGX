// Steps that change the target, the screen or the session at an unusual moment.
#include <citrogx/hand.hpp>
#include <citrogx/n64.hpp>

#include "device.hpp"
#include "picture.hpp"
#include <3ds.h>

#include <cstdio>

namespace gx = citrogx;
namespace host = gx::host;

#define CHECK(x)                                                                                       \
    do {                                                                                               \
        if (!(x)) {                                                                                    \
            std::fprintf(stderr, "%d: %s failed\n", __LINE__, #x);                                     \
            return false;                                                                              \
        }                                                                                              \
    } while (false)

namespace {
using namespace gx::hand;

constexpr float upperPixels[4][4]{{2 / 400.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
constexpr float lowerPixels[4][4]{{2 / 320.f, 0, 0, -1}, {0, -2 / 240.f, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
constexpr float layerPixels[4][4]{{2 / 128.f, 0, 0, -1}, {0, -2 / 128.f, 0, 1}, {0, 0, 1, 0}, {0, 0, 0, 1}};
constexpr auto color = look({{keep(Raster), keep(Raster)}});
constexpr auto paint = surface(color, pixels(Opaque, NoDepth));
constexpr auto solid = surface(color, pixels(Opaque, Opaque, {gx::native::Compare::Always, true}));

void box(float x, float y, float width, float height, u32 rgb, const gx::Surface& s = paint) {
    auto* v = gx::quads<gx::PlainVertex>(&s, gx::eye());
    for (int i = 0; i < 4; ++i) {
        v[i] = {i == 1 || i == 2 ? x + width : x, i < 2 ? y : y + height, -.25f,
                {u8(rgb >> 16), u8(rgb >> 8), u8(rgb), 255}};
    }
}
u32 upper(unsigned x, unsigned y) {
    const auto picture = host::lcd();
    const auto* c = picture.at(x, y);
    return u32(c[0]) << 16 | u32(c[1]) << 8 | c[2];
}
unsigned lower(unsigned x, unsigned y) {
    const auto* p = gx::lowerPicture();
    return p ? p[x * 240 + 239 - y] : ~0u;
}
bool clean() {
    return host::gpu()->missing().empty() && host::gpu()->broken().empty() && !gx::stopped();
}

// lastUse() is the usual way to wait before a resource goes away. A session without steps has no use.
bool waitsEndInEachSession() {
    for (unsigned steps : {5u, 0u, 1u}) {
        CHECK(gx::start());
        CHECK(!gx::start()); // One owner of the queue.
        CHECK(gx::waitDrawn(gx::lastUse()) && !gx::drawn(gx::step()));
        for (unsigned i = 0; i < steps; ++i) {
            gx::beginStep(1);
            CHECK(!gx::waitDrawn(gx::lastUse()));
            gx::endStep();
        }
        CHECK(gx::waitDrawn(gx::lastUse()));
        gx::stop();
    }
    return true;
}

bool aCopyReturnsToTheOpenPass() {
    for (bool copies : {false, true}) {
        CHECK(gx::start());
        gx::beginStep(1);
        gx::clearColor(0x101010FF);
        for (unsigned slot : {1u, 0u}) {
            CHECK(gx::beginLayer(slot));
            gx::flat(layerPixels);
            box(0, 0, 128, 128, 0xFF0000);
            if (copies) {
                gx::copyPicture(gx::Copy::Sharp, 0, 0, 400, 240, true);
            }
            box(0, 0, 64, 128, slot ? 0x0000FF : 0x00FF00);
        }
        gx::silhouette(3);
        gx::flat(layerPixels);
        if (copies) {
            gx::copyPicture(gx::Copy::Sharp, 0, 0, 400, 240, true);
        }
        box(0, 0, 64, 128, 0xFFFFFF);
        gx::picture();
        gx::flat(upperPixels);
        static constexpr auto image = look({{keep(Image0), keep(Image0)}});
        gx::Surface shows[3];
        for (unsigned i = 0; i < 3; ++i) {
            shows[i] = surface(image, pixels(Opaque, NoDepth));
            shows[i].image[0] = i < 2 ? gx::layerImage(i) : gx::silhouettes();
            const float left = 130.f * float(i);
            const auto from = i < 2 ? gx::Place{0, 1} : gx::inSilhouette(3, 0, 0);
            const auto to = i < 2 ? gx::Place{1, 0} : gx::inSilhouette(3, 1, 1);
            auto* v = gx::quads(&shows[i], gx::eye());
            v[0] = {left, 0, -.5f, from.s, from.t, {}};
            v[1] = {left + 128, 0, -.5f, to.s, from.t, {}};
            v[2] = {left + 128, 128, -.5f, to.s, to.t, {}};
            v[3] = {left, 128, -.5f, from.s, to.t, {}};
        }
        gx::endStep();
        gx::finish();
        CHECK(upper(20, 60) == 0x00FF00 && upper(100, 60) == 0xFF0000);
        CHECK(upper(150, 60) == 0x0000FF && upper(230, 60) == 0xFF0000);
        CHECK(upper(280, 60) == 0xFFFFFF && upper(360, 60) == 0x000000);
        CHECK(clean() && !gx::numbers().lost);
        gx::stop();
    }
    return true;
}

bool rewindDropsLaterEntriesOfBothScreens() {
    CHECK(gx::start());
    // The mark comes before the lower screen, which then goes away.
    gx::beginStep(1);
    gx::clearColor(0x000000FF);
    gx::flat(upperPixels);
    box(0, 0, 100, 100, 0xFF0000);
    void* const early = gx::mark();
    CHECK(early && gx::lowerScreen(0x0000FFFF));
    gx::flat(lowerPixels);
    box(0, 0, 100, 100, 0x00FF00);
    gx::rewind(early);
    gx::flat(upperPixels);
    box(200, 0, 100, 100, 0xFFFFFF);
    // The lower screen is free again in this step. A mark in it returns to it.
    CHECK(gx::lowerScreen(0xFF0000FF));
    gx::flat(lowerPixels);
    box(0, 0, 100, 100, 0xFFFF00);
    void* const inside = gx::mark();
    box(100, 0, 100, 100, 0xFFFFFF);
    gx::upperScreen();
    gx::flat(upperPixels);
    box(300, 0, 100, 100, 0x00FF00);
    gx::rewind(inside);
    gx::flat(lowerPixels);
    box(200, 0, 100, 100, 0x0000FF);
    gx::upperScreen();
    // This mark keeps what the lower screen has.
    gx::flat(upperPixels);
    void* const late = gx::mark();
    box(0, 100, 100, 100, 0xFFFFFF);
    gx::rewind(late);
    gx::rewind(nullptr);
    gx::flat(upperPixels);
    box(100, 100, 100, 100, 0x00FFFF);
    gx::endStep();
    gx::finish();
    CHECK(upper(50, 50) == 0xFF0000 && upper(250, 50) == 0xFFFFFF && upper(350, 50) == 0);
    CHECK(upper(50, 150) == 0 && upper(150, 150) == 0x00FFFF);
    CHECK(lower(50, 50) == 0xFFE0 && lower(150, 50) == 0xF800 && lower(250, 50) == 0x001F);
    CHECK(clean() && !gx::numbers().lost);
    gx::stop();
    return true;
}

// The two screens share a list and a target. Lower draws that fill the list must not reach the upper LCD.
bool aFullLowerScreenKeepsTheUpperPicture() {
    gx::n64::Room room;
    room.listWords = 16 * 1024;
    CHECK(gx::n64::start(nullptr, room));
    gx::beginStep(1);
    gx::clearColor(0xFF0000FF);
    gx::endStep();
    gx::finish();
    for (unsigned count : {3000u, 10u}) {
        const auto lost = gx::numbers().lost;
        gx::beginStep(1);
        gx::clearColor(0x00FF00FF);
        const auto question = gx::askDepth(50, 50);
        CHECK(gx::lowerScreen(0x0000FFFF));
        gx::flat(lowerPixels);
        for (unsigned i = 0; i < count; ++i) {
            gx::scissor(int(i % 300), 0, 20, 240);
            box(0, 0, 320, 240, 0xFFFFFF, solid);
        }
        gx::endStep();
        gx::finish();
        const bool full = count == 3000;
        CHECK((gx::numbers().lost > lost) == full);
        CHECK(upper(350, 200) == (full ? 0xFF0000 : 0x00FF00) && upper(100, 100) == upper(350, 200));
        CHECK(lower(5, 200) == 0xFFFF && lower(300, 200) == (full ? 0xFFFF : 0x001F));
        u32 depth = 0;
        CHECK(gx::depthAnswer(question, depth) == !full && (full || depth == 0xFFFFFF));
        CHECK(clean());
    }
    gx::stop();
    return true;
}

bool aKeptUpperPictureHasNoDepth() {
    CHECK(gx::start());
    gx::beginStep(1);
    const auto question = gx::askDepth(50, 50);
    gx::keepUpper();
    CHECK(question != ~0u && gx::askDepth(50, 50) == ~0u);
    CHECK(gx::lowerScreen());
    gx::flat(lowerPixels);
    box(0, 0, 320, 240, 0xFFFFFF, solid);
    gx::endStep();
    gx::finish();
    u32 depth = 0x123456;
    CHECK(!gx::depthAnswer(question, depth) && depth == 0x123456);
    gx::stop();
    return true;
}

// A draw, a wait or an answer that arrives late belongs to the session that has ended.
bool nothingOutlivesASession() {
    CHECK(gx::start());
    gx::beginStep(1);
    gx::flat(upperPixels);
    const auto question = gx::askDepth(50, 50);
    box(0, 0, 400, 240, 0xFFFFFF, solid);
    const auto* open = gx::keepBytes(16);
    gx::endStep();
    gx::finish();
    u32 depth = 0;
    CHECK(open && question != ~0u && gx::depthAnswer(question, depth));
    gx::stop();
    gx::waitRefresh(gx::refreshes() + 1000000); // No refresh comes.
    CHECK(!gx::keepBytes(16) && !gx::vertexBytes(32) && !gx::keepSurface(paint));
    box(0, 0, 400, 240, 0xFFFFFF, solid);
    gx::flat(upperPixels);
    gx::copyPicture(gx::Copy::Sharp, 0, 0, 400, 240);
    CHECK(gx::start());
    gx::beginStep(1);
    CHECK(gx::askDepth(50, 50) != question);
    gx::endStep();
    gx::finish();
    CHECK(!gx::depthAnswer(question, depth) && !gx::numbers().lost && clean());
    gx::stop();
    return true;
}
} // namespace

int main() {
    if (gx::lowerPicture()) {
        std::fputs("lowerPicture() before the first lower picture\n", stderr);
        return 1;
    }
    const bool passed = waitsEndInEachSession() && aCopyReturnsToTheOpenPass() &&
                        rewindDropsLaterEntriesOfBothScreens() && aFullLowerScreenKeepsTheUpperPicture() &&
                        aKeptUpperPictureHasNoDepth() && nothingOutlivesASession();
    std::puts(passed ? "6 groups passed" : "FAILED");
    return passed ? 0 : 1;
}
