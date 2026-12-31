#include "snes_bitmap.hpp"
#include "snes_effects.hpp"
#include "snes_video.hpp"
#include "snes_tiles.hpp"
#include "snes_math.hpp"
#include "snes_spans.hpp"
#include <cstdio>

int main() {
    bool ok = true;
    auto check = [&](bool result, const char* name) {
        if (!result) {
            std::fprintf(stderr, "Failed %s\n", name);
            ok = false;
        }
    };
    check(snes_test::nativeCode(), "native entry points and clocks");
    check(snes_test::video(), "transfers and video memory");
    check(snes_test::layers(), "scroll and priority");
    check(testSnesBitmap(), "bitmaps and text");
    check(testSnesEffects(), "windows and effects");
    check(testSnesTiles(), "tiles and objects");
    check(testSnesMath(), "word math and projection");
    check(testSnesSpans(), "spans and lines");
    return ok ? 0 : 1;
}
