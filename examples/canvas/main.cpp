// Read back synthetic images before displaying the results on the two LCDs.
#include <citrogx/canvas.h>
#include <3ds.h>

namespace {
constexpr unsigned side = 64;
constexpr u32 colors[] = {0xff0000ff, 0x00ff00ff, 0x0000ffff, 0xffff00ff}; // RGBA8
constexpr u16 packed[] = {0xf801, 0x07c1, 0x003f, 0xffc1};                 // RGBA5551
constexpr u32 black = 0x00010001;
constexpr u32 ink = 0xfff9f5ea, good = 0xffacdf52, bad = 0xff7065ff; // Solid ABGR

struct Data {
    u32 source[side * side];
    u32 reversed[side * side];
    CgxVertex vertices[16];
    u16 indices[24];
    alignas(128) u16 tiles[128 * 128];
    u32 corrected[side * side];
    u16 blend[128 * 128];
};
Data* data;
CgxImage top{}, bottom{}, atlas{}, picture{}, converted{};
enum Check { UV, Scissor, Stencil, Depth, ABGR, Blend, Count };
constexpr const char* labels[] = {"UV", "SCISSOR", "STENCIL", "DEPTH", "ABGR", "BLEND"};
bool pass[Count];

unsigned quadrant(unsigned x, unsigned y) {
    return (x >= 32 ? 1 : 0) + (y >= 32 ? 2 : 0);
}

bool prepare() {
    for (unsigned i = 0; i < side * side; ++i) {
        data->source[i] = colors[quadrant(i % side, i / side)];
        data->reversed[i] = __builtin_bswap32(data->source[i]);
    }
    // Quad 0 spans the upper left quadrant and samples the whole atlas.
    // The others fill the target with green, blue or yellow at distinct depths.
    constexpr u16 order[] = {0, 1, 2, 2, 1, 3};
    for (unsigned q = 0; q < 4; ++q) {
        for (unsigned i = 0; i < 4; ++i) {
            const float size = q ? 2.f : 1.f;
            auto& v = data->vertices[q * 4 + i];
            v.x = (i & 1 ? size : 0.f) - 1.f;
            v.y = 1.f - (i & 2 ? size : 0.f);
            v.z = q == 2 ? -0.75f : -0.25f;
            v.u = q ? (q & 1 ? 3072 : 1024) : (i & 1 ? 4096 : 0);
            v.v = q ? (q & 2 ? 1024 : 3072) : (i & 2 ? 0 : 4096);
        }
        for (unsigned i = 0; i < 6; ++i) {
            data->indices[6 * q + i] = 4 * q + order[i];
        }
    }
    return R_SUCCEEDED(GSPGPU_FlushDataCache(data, sizeof(Data)));
}

// The reference uses top-left coordinates. PICA scissor bounds start at the bottom.
bool draw(CgxPaint p, unsigned quad, unsigned x0, unsigned y0, unsigned x1, unsigned y1) {
    p.left = x0;
    p.right = x1;
    p.bottom = 128 - y1;
    p.top = 128 - y0;
    return cgxCanvasTriangles(&p, data->indices + quad * 6, 6);
}

bool geometry() {
    CgxPaint paint{};
    paint.depthFunc = GPU_ALWAYS;
    paint.writeMask = GPU_WRITE_COLOR;
    if (!cgxCanvasTarget(&picture, false, true, black) || !cgxCanvasBind(&atlas, data->vertices) ||
        !draw(paint, 0, 0, 0, 128, 128) || !draw(paint, 1, 71, 9, 121, 55) ||
        !draw(paint, 2, 77, 15, 115, 49)) {
        return false;
    }

    // Write only stencil bit 2. A larger yellow quad must reveal exactly the cross.
    paint.writeMask = 0;
    paint.stencil = true;
    paint.stencilFunc = GPU_ALWAYS;
    paint.reference = paint.compareMask = paint.writeStencil = 4;
    paint.passOp = GPU_STENCIL_REPLACE;
    if (!draw(paint, 1, 22, 70, 42, 122) || !draw(paint, 1, 6, 86, 58, 106)) {
        return false;
    }
    paint.writeMask = GPU_WRITE_COLOR;
    paint.writeStencil = 0;
    paint.stencilFunc = GPU_EQUAL;
    paint.passOp = GPU_STENCIL_KEEP;
    if (!draw(paint, 3, 0, 64, 64, 128)) {
        return false;
    }

    // Draw the nearer blue square first. Yellow must lose only where they overlap.
    paint.stencil = false;
    paint.depthFunc = GPU_GREATER;
    paint.writeMask = GPU_WRITE_ALL;
    return draw(paint, 2, 70, 70, 106, 106) && draw(paint, 3, 86, 86, 122, 122) &&
           cgxCanvasReadback(&picture, data->tiles);
}

// With a white destination and red source, subtract 8 from red. Select
// 255/255 of the result and 0/255 of the destination. Expect red level 30.
bool checkFactors() {
    CgxPaint p{};
    p.depthFunc = GPU_ALWAYS;
    p.writeMask = GPU_WRITE_COLOR;
    p.blend = true;
    p.factors = 0x00ffffff;
    p.subtract = 0x000008;
    return cgxCanvasTarget(&picture, false, true, 0xffffffff) &&
           cgxCanvasBind(&atlas, data->vertices) && draw(p, 0, 0, 0, 32, 32) &&
           cgxCanvasReadback(&picture, data->blend);
}

bool render() {
    if (!cgxCanvasBegin(false)) {
        return false;
    }
    constexpr CgxRect full{0, 0, side, side};
    const bool recorded = cgxCanvasUpload(&atlas, data->source, side, side) && checkFactors() &&
                          geometry() && cgxCanvasUpload(&atlas, data->reversed, side, side) &&
                          cgxCanvasTarget(&converted, false, true, 0) &&
                          cgxCanvasQuad(&atlas, full, full, false, true, 0) &&
                          cgxCanvasReadback(&converted, data->corrected);
    const bool submitted = cgxCanvasEnd();
    cgxCanvasWait();
    return recorded && submitted &&
           R_SUCCEEDED(GSPGPU_InvalidateDataCache(data->blend, sizeof(data->blend))) &&
           R_SUCCEEDED(GSPGPU_InvalidateDataCache(data->tiles, sizeof(data->tiles))) &&
           R_SUCCEEDED(GSPGPU_InvalidateDataCache(data->corrected, sizeof(data->corrected)));
}

void check(bool valid) {
    for (auto& result : pass) {
        result = valid;
    }
    if (!valid) {
        return;
    }
    // Compare every pixel, including both sides of each half-open boundary.
    for (unsigned y = 0; y < side; ++y) {
        for (unsigned x = 0; x < side; ++x) {
            const auto* row = data->tiles + y * 128 + x;
            const unsigned q = quadrant(x, y);
            if (x < 32 && y < 32) {
                pass[Blend] &= data->blend[y * 128 + x] == 0xf001;
            }
            pass[UV] &= row[0] == packed[q];
            const bool rim = x >= 7 && x < 57 && y >= 9 && y < 55;
            const bool inside = x >= 13 && x < 51 && y >= 15 && y < 49;
            pass[Scissor] &= row[64] == (inside ? packed[2] : rim ? packed[1] : 1);
            const bool cross =
                (x >= 22 && x < 42 && y >= 6 && y < 58) || (x >= 6 && x < 58 && y >= 22 && y < 42);
            pass[Stencil] &= row[64 * 128] == (cross ? packed[3] : 1);
            const bool front = x >= 6 && x < 42 && y >= 6 && y < 42;
            const bool back = x >= 22 && x < 58 && y >= 22 && y < 58;
            pass[Depth] &= row[64 * 128 + 64] == (front ? packed[2] : back ? packed[3] : 1);
            pass[ABGR] &= data->corrected[y * side + x] == colors[q];
        }
    }
}

// Five rows of three bits. Keep the status display independent of font assets.
bool text(float x, float y, float size, const char* s, u32 color) {
    static constexpr u16 glyphs[] = {
        025755, 065656, 074447, 065556, 074747, 074744, 074557, 055755, 072227,
        011157, 055655, 044447, 057555, 075555, 075557, 075744, 075577, 075655,
        074717, 072222, 055557, 055552, 055575, 055255, 055222, 071247,
    };
    for (; *s; ++s, x += 4 * size) {
        if (*s < 'A' || *s > 'Z') {
            continue;
        }
        const unsigned bits = glyphs[*s - 'A'];
        for (unsigned i = 0; i < 15; ++i) {
            if ((bits & (1u << (14 - i))) &&
                !cgxCanvasQuad(nullptr, {}, {x + (i % 3) * size, y + (i / 3) * size, size, size}, false,
                               false, color)) {
                return false;
            }
        }
    }
    return true;
}

bool display(bool valid, bool all) {
    if (!cgxCanvasBegin(false)) {
        return false;
    }
    bool ok = cgxCanvasTarget(&top, true, true, 0x101728ff);
    if (valid) {
        ok = ok && cgxCanvasQuad(&picture, {0, 0, 128, 128}, {16, 24, 192, 192}, false, false, 0) &&
             cgxCanvasQuad(&converted, {0, 0, 64, 64}, {240, 24, 128, 128}, false, false, 0);
    }
    ok = ok && text(244, 171, 8, all ? "PASS" : "FAIL", all ? good : bad) &&
         cgxCanvasPresent(&top, true) && cgxCanvasTarget(&bottom, true, true, 0x101728ff) &&
         text(20, 14, 4, "CANVAS", ink);
    for (unsigned i = 0; i < Count; ++i) {
        const float y = 44 + i * 27;
        ok = ok && text(20, y, 4, labels[i], ink) &&
             text(240, y, 4, pass[i] ? "PASS" : "FAIL", pass[i] ? good : bad);
    }
    ok = ok && text(20, 214, 2, "A RETEST    START EXIT", ink) && cgxCanvasPresent(&bottom, false);
    return cgxCanvasEnd() && ok;
}
} // namespace

int main() {
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    data = static_cast<Data*>(linearMemAlign(sizeof(Data), 128));
    bool running = cgxCanvasInit(128 * 1024) && cgxImageInit(&top, 240, 400, CGX_RGBA8, true, false) &&
                   cgxImageInit(&bottom, 240, 320, CGX_RGBA8, true, false);
    const bool ready = running && data && prepare() &&
                       cgxImageInit(&atlas, side, side, CGX_RGBA8, true, false) &&
                       cgxImageInit(&picture, 128, 128, CGX_RGBA5551, true, true) &&
                       cgxImageInit(&converted, side, side, CGX_RGBA8, true, false);
    bool retest = true, all = false;
    while (running && aptMainLoop()) {
        hidScanInput();
        const u32 keys = hidKeysDown();
        if (keys & KEY_START) {
            break;
        }
        if (retest || (keys & KEY_A)) {
            const bool valid = ready && render();
            check(valid);
            all = true;
            for (bool result : pass) {
                all &= result;
            }
            running = display(valid, all);
            retest = false;
        }
        gspWaitForVBlank();
    }
    cgxCanvasWait();
    cgxImageFree(&converted);
    cgxImageFree(&picture);
    cgxImageFree(&atlas);
    cgxImageFree(&bottom);
    cgxImageFree(&top);
    cgxCanvasExit();
    if (data) {
        linearFree(data);
    }
    gfxExit();
    return running && all ? 0 : 1;
}
