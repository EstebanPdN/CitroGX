// Link both scene families with the C and DS backends. Each must refuse to steal GSP callbacks.
#include <citrogx/canvas.h>
#include <citrogx/ds/video.hpp>
#include <citrogx/hd.hpp>
#include <citrogx/n64.hpp>
#include <citrogx/raster.h>
#include <3ds.h>
#include <cstdio>

namespace {
namespace ds = citrogx::ds::video;
bool exclusive() {
    return !cgxCanvasInit(4096) && !cgxInit() && !ds::start(4096) && !citrogx::start() &&
           !citrogx::startDual() && !citrogx::n64::start() && !render::start();
}

bool test() {
    if (cgxCanvasInit(3) || ds::start(0)) return false;
    for (unsigned n = 0; n < 2; ++n) {
        if (!cgxCanvasInit(4096) || !exclusive()) return false;
        cgxShutdown(); // A different backend's shutdown cannot take this claim.
        if (!exclusive()) return false;
        cgxCanvasExit();
        if (!cgxInit() || !exclusive()) return false;
        cgxShutdown();
        if (!ds::start(4096) || !exclusive()) return false;
        ds::fini();
        if (!render::start(render::Profile::Compact) || !exclusive()) return false;
        render::stop();
        if (!citrogx::start() || !exclusive()) return false;
        citrogx::stop();
        std::printf("  Round %u   PASS\n", n + 1);
    }
    return true;
}
} // namespace

int main() {
    gfxInit(GSP_BGR8_OES, GSP_RGB565_OES, false);
    consoleInit(GFX_BOTTOM, nullptr);
    std::puts("\n  GSP ownership\n\n  Canvas / Raster / DS / HD / Scene\n");
    const bool ok = test();
    std::printf("\n  %s   START to exit\n", ok ? "PASS" : "FAIL");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    return ok ? 0 : 1;
}
