// Exercise the same public headers as a C port. No cartridge or external files.
#include <citrogx/gba.h>
#include <3ds.h>
#include <cstdlib>
#include <initializer_list>
#include "../common/pixel_text.hpp"
#include "gba_composite.h"
#include "gba_flow.h"
#include "gba_runtime.h"
#include "gba_video.h"

namespace {
constexpr unsigned side = 128;
constexpr u32 ink = 0xfff9f5ea, good = 0xffacdf52, bad = 0xff7065ff;
constexpr u16 red = 0xf801, green = 0x07c1, blue = 0x003f, black = 1;
enum Quad { Checkers, Mask, Paint, Near, Far, Base, Overlay, Quads };
struct Scene {
    CgxVertex vertices[4 * Quads];
    u16 indices[6 * Quads];
    alignas(128) u16 pixels[side * side];
};
Scene* scene;
CgxImage top{}, bottom{}, target{}, atlas{};

bool diamond(int x, int y) {
    return abs(2 * x - 7) + abs(2 * y - 7) <= 8;
}

bool prepare() {
    u16 palette[256]{};
    palette[1] = 31;
    palette[2] = 31 << 5;
    palette[3] = 31 << 10;
    u8 checker[32], cutout[64], solid[32];
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            cutout[y * 8 + x] = diamond(x, y) ? 2 : 0;
            checker[y * 4 + x / 2] = y & 1 ? 0x13 : 0x31;
        }
    }
    // Four slots in a 16x16 texture. Zero in the cutout leaves the target unchanged.
    auto* tiles = static_cast<u16*>(atlas.data);
    if (!cgxGbaPalette(palette, palette, 256) || !cgxGbaTile4(tiles, checker, palette) ||
        !cgxGbaTile8(tiles + 64, cutout, palette)) {
        return false;
    }
    for (unsigned i = 0; i < 2; ++i) {
        memset(solid, i ? 0x33 : 0x11, sizeof solid);
        cgxGbaTile4(tiles + 128 + 64 * i, solid, palette);
    }
    constexpr unsigned slots[]{0, 1, 2, 1, 3, 3, 2};
    constexpr CgxRect boxes[]{{0, 0, 64, 64},   {64, 0, 64, 64},  {64, 0, 64, 64}, {4, 68, 48, 48},
                              {20, 84, 40, 40}, {64, 64, 64, 64}, {64, 64, 64, 64}};
    for (unsigned i = 0; i < Quads; ++i) {
        const float z = i == Near ? cgxGbaObjDepth(0) : i == Far ? cgxGbaObjDepth(31) : 0;
        if (!cgxGbaTileQuad(scene->vertices + 4 * i, slots[i], 16, i == Checkers, false, boxes[i], side,
                            side, z)) {
            return false;
        }
    }
    return cgxGbaQuadIndices(scene->indices, 6 * Quads, Quads) &&
           R_SUCCEEDED(GSPGPU_FlushDataCache(tiles, atlas.size)) &&
           R_SUCCEEDED(GSPGPU_FlushDataCache(scene, sizeof(Scene)));
}

bool draw(Quad q, CgxPaint p, unsigned first = 0, unsigned count = side) {
    return cgxGbaBand(&p, 0, side, first, count, side, 0, true) &&
           cgxCanvasTriangles(&p, scene->indices + 6 * q, 6);
}

bool paint() {
    constexpr unsigned any = CGX_GBA_WINDOW_ANY;
    const auto opaque = cgxGbaColorPaint(false, any, true, nullptr);
    if (!cgxCanvasTarget(&target, false, true, cgxGbaClearColor(0)) ||
        !cgxCanvasBind(&atlas, scene->vertices) || !draw(Checkers, opaque) ||
        !draw(Mask, cgxGbaObjWindow()) ||
        !draw(Paint, cgxGbaColorPaint(false, CGX_GBA_WINDOW_INSIDE, true, nullptr))) {
        return false;
    }
    // Reverse the color order. The nearer object must win overlap by depth alone.
    for (Quad q : {Near, Far}) {
        if (!draw(q, cgxGbaObjPriority(any, true))) {
            return false;
        }
    }
    for (Quad q : {Near, Far}) {
        if (!draw(q, cgxGbaColorPaint(true, any, true, nullptr))) {
            return false;
        }
    }
    // Alternate eligible bands. Over blue add red, elsewhere copy only red.
    CgxGbaBlend fx{};
    fx.secondTarget = true;
    for (unsigned line = 64; line < 128; line += 16) {
        if (!draw(Base, cgxGbaColorPaint(false, any, true, &fx), line, 8)) {
            return false;
        }
    }
    CgxGbaBlend layers[2];
    // BG0 is first target, BG1 is second, EVA = EVB = 16.
    if (cgxGbaPlanLayer(layers, 0, 63, false, 0x0241, 0x1010, 0) != 2) {
        return false;
    }
    for (const auto& layer : layers) {
        if (!draw(Overlay, cgxGbaColorPaint(false, any, true, &layer))) {
            return false;
        }
    }
    return cgxCanvasReadback(&target, scene->pixels);
}

u16 expected(int x, int y) {
    if (y < 64) {
        if (x < 64) {
            return ((x / 8 + y / 8) & 1) ? red : blue;
        }
        return diamond((x - 64) / 8, y / 8) ? red : black;
    }
    if (x >= 64) {
        return y & 8 ? red : red | blue;
    }
    if (x >= 4 && x < 52 && y >= 68 && y < 116 && diamond((x - 4) / 6, (y - 68) / 6)) {
        return green;
    }
    return x >= 20 && x < 60 && y >= 84 && y < 124 ? blue : black;
}

unsigned compare() {
    if (!cgxCanvasBegin(false)) {
        return UINT32_MAX;
    }
    const bool ok = paint();
    if (!cgxCanvasEnd() || !ok) {
        return UINT32_MAX;
    }
    cgxCanvasWait();
    if (R_FAILED(GSPGPU_InvalidateDataCache(scene->pixels, sizeof scene->pixels))) {
        return UINT32_MAX;
    }
    unsigned differences = 0;
    for (unsigned y = 0; y < side; ++y) {
        for (unsigned x = 0; x < side; ++x) {
            differences += scene->pixels[y * side + x] != expected(x, y);
        }
    }
    return differences;
}

bool display(const unsigned (&checks)[8], bool all) {
    if (!cgxCanvasBegin(false)) {
        return false;
    }
    bool ok = cgxCanvasTarget(&top, true, true, 0x101728ff);
    if (checks[7] != UINT32_MAX) {
        ok = ok && cgxCanvasQuad(&target, {0, 0, 128, 128}, {18, 24, 192, 192}, false, false, 0);
    }
    ok = ok && pixelText(238, 56, 4, "CITROGX", ink) && pixelText(238, 89, 4, "GBA", ink) &&
         pixelText(238, 141, 8, all ? "PASS" : "FAIL", all ? good : bad) &&
         cgxCanvasPresent(&top, true) && cgxCanvasTarget(&bottom, true, true, 0x101728ff);
    constexpr const char* labels[]{"SUPPORT", "ASSETS",    "BATCHES", "GEOMETRY",
                                   "VIDEO",   "COMPOSITE", "FLOW",    "GPU PIXELS"};
    for (unsigned i = 0; i < 8; ++i) {
        float y = 12 + i * 25;
        ok = ok && pixelText(20, y, 3, labels[i], ink) &&
             pixelText(245, y, 3, checks[i] ? "FAIL" : "PASS", checks[i] ? bad : good);
    }
    ok = ok && pixelText(20, 215, 2, "A RETEST    START EXIT", ink) && cgxCanvasPresent(&bottom, false);
    return cgxCanvasEnd() && ok;
}
} // namespace

int main() {
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    scene = static_cast<Scene*>(linearMemAlign(sizeof(Scene), 128));
    bool running = cgxCanvasInit(128 * 1024) && cgxImageInit(&top, 240, 400, CGX_RGBA8, true, false) &&
                   cgxImageInit(&bottom, 240, 320, CGX_RGBA8, true, false);
    const bool ready = running && scene && cgxImageInit(&atlas, 16, 16, CGX_RGBA5551, false, false) &&
                       cgxImageInit(&target, side, side, CGX_RGBA5551, true, true) && prepare();
    bool again = true, all = false;
    while (running && aptMainLoop()) {
        hidScanInput();
        const u32 keys = hidKeysDown();
        if (keys & KEY_START) {
            break;
        }
        if (again || (keys & KEY_A)) {
            const unsigned checks[]{checkGbaSupport(), checkGbaAssets(),
                                    checkGbaBatches(), checkGbaGeometry(),
                                    checkGbaVideo(),   checkGbaComposite(),
                                    checkGbaFlow(),    ready ? compare() : UINT32_MAX};
            all = true;
            for (unsigned n : checks) {
                all &= n == 0;
            }
            running = display(checks, all);
            again = false;
        }
        gspWaitForVBlank();
    }
    cgxCanvasWait();
    for (CgxImage* image : {&atlas, &target, &top, &bottom}) {
        cgxImageFree(image);
    }
    cgxCanvasExit();
    if (scene) {
        linearFree(scene);
    }
    gfxExit();
    return running && all ? 0 : 1;
}
