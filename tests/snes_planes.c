// Two rows of synthetic overlapping objects. Force an actual color/depth/
// stencil pass followed by a readback, with no application data.
#include <citrogx/snes.h>
#include <stdlib.h>
#include <string.h>

enum { Width = 64, Height = 64 }; // The least size of a transfer on a console.
typedef struct {
    CgxRasterVertex vertices[8][6];
    uint32_t pixels[Width * Height];
} Picture;

static bool drawLayers(Picture* p, CgxTexture* white, CgxTexture* target, void* depth) {
    CgxSnesPlanes layers = cgxSnesPlanes(false);
    // Blue background, green raised tile, two red objects, one transparent
    // object, gold second object and a magenta decoration on the lower row.
    static const struct {
        unsigned left, top, right, z;
        uint32_t color;
    } boxes[] = {{0, 0, 64, 100, 0xffff0000}, {0, 0, 16, 300, 0xff00ff00},
                 {0, 0, 16, 200, 0xff0000ff}, {32, 0, 48, 200, 0x000000ff},
                 {48, 0, 56, 200, 0xff0000ff}, {0, 0, 56, 400, 0xff00ffff},
                 {0, 8, 64, 0, 0xffff00ff}};
    for (unsigned i = 0; i < sizeof(boxes) / sizeof(*boxes); ++i) {
        cgxSnesQuad(p->vertices[i], boxes[i].left, boxes[i].top, boxes[i].right, Height,
                    0, 4096, 4096, 0, boxes[i].z, boxes[i].color);
    }
    if (R_FAILED(GSPGPU_FlushDataCache(p, sizeof(*p))) || !cgxBegin()) return false;
    const unsigned dim = GX_BUFFER_DIM(Width, Height);
    const unsigned rgba = GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                          GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8);
    const bool ok = cgxTarget(target, depth, Width, Height, true) &&
                    cgxDraw(&layers.mark[0], white, NULL, p->vertices[0], 6) &&
                    cgxDraw(&layers.mark[1], white, NULL, p->vertices[1], 6) &&
                    cgxDraw(&layers.markedObject, white, NULL, p->vertices[2], 24) &&
                    cgxDraw(&layers.decoration, white, NULL, p->vertices[6], 6) &&
                    cgxTransfer(target->data, dim, p->pixels, dim, rgba);
    bool submitted = cgxEnd();
    if (!cgxWait(-1) || !submitted || !ok ||
        R_FAILED(GSPGPU_InvalidateDataCache(p->pixels, sizeof(p->pixels)))) {
        return false;
    }
    for (unsigned y = 0; y < Height; ++y) {
        for (unsigned x = 0; x < Width; ++x) {
            uint32_t expected = x < 16 ? 0x00ff00ffu : x < 48 ? 0xffff00ffu :
                                x < 56 ? 0xff0000ffu : y < 8 ? 0x0000ffffu : 0xff00ffffu;
            if (p->pixels[y * Width + x] != expected) return false;
        }
    }
    return true;
}

bool checkSnesPlanes(void) {
    CgxTexture white = {0}, target = {0};
    void* depth = vramMemAlign(Width * Height * 4, 128);
    Picture* p = linearMemAlign(sizeof(*p), 128);
    bool ok = depth && p && cgxTextureInit(&white, 8, 8, GPU_RGBA8, false) &&
              cgxTextureInit(&target, Width, Height, GPU_RGBA8, true);
    if (ok) {
        memset(white.data, 255, white.size);
        ok = R_SUCCEEDED(GSPGPU_FlushDataCache(white.data, white.size)) &&
             drawLayers(p, &white, &target, depth);
    }
    cgxTextureFree(&target);
    cgxTextureFree(&white);
    if (p) linearFree(p);
    if (depth) vramFree(depth);
    return ok;
}
