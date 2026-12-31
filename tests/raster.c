/* On-device dual LCD test. Green checks mean all six probes passed.
 * The bars below each image report the probes in order. Press START to exit. */
#include <citrogx/raster.h>

enum { TextureWidth = 64, TextureHeight = 32, Pass = 63 };
static const uint16_t rgb565[] = {0xf800, 0x07e0, 0x001f, 0xffff};
static const uint32_t argb[] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff};

/* The crop starts at (8,8). Magenta outside it reveals a sampling error.
 * The lower LCD reverses the colors to detect a stale texture binding. */
static bool upload(CgxTexture* image, bool top) {
    if (!cgxTextureInit(image, TextureWidth, TextureHeight, top ? GPU_RGBA8 : GPU_RGB565, true)) {
        return false;
    }
    void* pixels = linearMemAlign(image->size, 128);
    if (!pixels) {
        return false;
    }
    for (unsigned y = 0; y < TextureHeight; ++y) {
        for (unsigned x = 0; x < TextureWidth; ++x) {
            unsigned i = y * TextureWidth + x;
            bool inside = x >= 8 && x < 40 && y >= 8 && y < 24;
            unsigned color = (x >= 28) + 2 * (y >= 14);
            if (top) {
                ((uint32_t*)pixels)[i] = inside ? argb[color] : 0xffff00ff;
            } else {
                ((uint16_t*)pixels)[i] = inside ? rgb565[3 - color] : 0xf81f;
            }
        }
    }
    unsigned format = top ? GX_TRANSFER_FMT_RGBA8 : GX_TRANSFER_FMT_RGB565;
    unsigned dim = GX_BUFFER_DIM(TextureWidth, TextureHeight);
    unsigned flags = GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_IN_FORMAT(format) |
                     GX_TRANSFER_OUT_FORMAT(format);
    bool ok = R_SUCCEEDED(GSPGPU_FlushDataCache(pixels, image->size)) &&
              cgxTransfer(pixels, dim, image->data, dim, flags);
    linearFree(pixels);
    return ok;
}

static bool draw(gfxScreen_t lcd, const CgxTexture* image, int probes) {
    bool top = lcd == GFX_TOP;
    int width = top ? 400 : 320, span = width - 144;
    if (!cgxScreen(lcd, true) || !cgxRect(16, 16, width - 32, 208, 0xff302018) ||
        !cgxBlit(image, top, 32, 32, span, 128, 8, 8, 32, 16) ||
        !cgxRect(32, 172, span, 12, 0xffffffff) ||
        !cgxRect(32 + span / 2, 172, span / 2, 12, 0x80000000)) {
        return false;
    }
    if (probes < 0) {
        return true;
    }
    const uint32_t green = 0xff83e63a, red = 0xff5050ff;
    for (int n = 0; n < 6; ++n) {
        int x = 32 + n * span / 6;
        if (!cgxRect(x, 198, 32 + (n + 1) * span / 6 - x - 4, 8,
                     probes & (1 << n) ? green : red)) {
            return false;
        }
    }
    for (int i = 0; i < 9; ++i) {
        int x = width - 84 + i * 5;
        if (probes == Pass) {
            if (!cgxRect(x, i < 3 ? 96 + 5 * i : 126 - 5 * i, 8, 8, green)) {
                return false;
            }
        } else if (!cgxRect(x, 76 + 5 * i, 8, 8, red) || !cgxRect(x, 116 - 5 * i, 8, 8, red)) {
            return false;
        }
    }
    return true;
}

static uint16_t pixel(const uint16_t* data, int x, int y) {
    return data[x * 240 + 239 - y];
}

static int check(gfxScreen_t lcd) {
    bool top = lcd == GFX_TOP;
    unsigned width = top ? 400 : 320, span = width - 144;
    u16 rows, columns;
    const uint16_t* data = (const uint16_t*)gfxGetFramebuffer(lcd, GFX_LEFT, &rows, &columns);
    if (!data || rows != 240 || columns != width ||
        R_FAILED(GSPGPU_InvalidateDataCache(data, width * 240 * sizeof(*data)))) {
        return 0;
    }
    int probes = 0;
    for (int i = 0; i < 4; ++i) {
        int x = 32 + (i & 1 ? 7 : 1) * span / 8, y = i < 2 ? 48 : 136;
        if (pixel(data, x, y) == rgb565[top ? i : 3 - i]) {
            probes |= 1 << i;
        }
    }
    /* Black at half opacity over white. Allow one quantization step. */
    uint16_t gray = pixel(data, 32 + 3 * span / 4, 178);
    unsigned r = gray >> 11, g = (gray >> 5) & 63, b = gray & 31;
    if (r >= 15 && r <= 16 && g >= 31 && g <= 32 && b >= 15 && b <= 16) {
        probes |= 16;
    }
    if (!pixel(data, 4, 120) && !pixel(data, width - 5, 120) && !pixel(data, 80, 232)) {
        probes |= 32;
    }
    return probes;
}

bool checkRgb5(void);

int main(void) {
    gfxInit(GSP_RGB565_OES, GSP_RGB565_OES, false);
    if (!cgxInit()) {
        gfxExit();
        return 1;
    }
    const bool colors = checkRgb5();
    CgxTexture top = {0}, bottom = {0};
    bool ok = upload(&top, true) && upload(&bottom, false);
    int upper = -1, lower = -1;
    unsigned warmup = 2;
    while (ok && aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        if (!cgxBegin()) {
            ok = false;
            break;
        }
        ok = draw(GFX_TOP, &top, upper) && draw(GFX_BOTTOM, &bottom, lower);
        // A seventh indicator reports the offscreen 65,536-pixel comparison.
        ok = cgxRect(244, 198, 32, 8, colors ? 0xff83e63a : 0xff5050ff) && ok;
        ok = cgxEnd() && cgxWait(-1) && ok;
        gspWaitForVBlank();
        /* gfxGetFramebuffer returns the next back buffer after the swap. */
        if (ok && warmup && --warmup == 0) {
            upper = check(GFX_TOP);
            lower = check(GFX_BOTTOM);
        }
    }
    cgxWait(-1);
    cgxTextureFree(&bottom);
    cgxTextureFree(&top);
    cgxShutdown();
    gfxExit();
    return ok && colors && upper == Pass && lower == Pass ? 0 : 1;
}
