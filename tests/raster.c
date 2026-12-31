/* On-device dual LCD test. Green checks mean all six LCD probes passed.
 * Two extra bars on the bottom display report tint and RGB5. Press START to exit. */
#include <citrogx/raster.h>

enum { TextureWidth = 64, TextureHeight = 32, Pass = 63 };
static const uint16_t rgb565[] = {0xf800, 0x07e0, 0x001f, 0xffff};
static const uint32_t argb[] = {0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffffff};
static const uint32_t tint[] = {0xff000000, 0xff424142, 0xff848284, 0xffc6c3c6, 0x0042a2e7, 0xffffffff};
static const uint16_t tintedWhite[] = {0, 0x4208, 0x8410, 0xc618, 0xe508, 0xffff};
enum { TintCount = sizeof(tint) / sizeof(*tint) };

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
            } else if (y < 8 && x >= 48) {
                /* Middle gray and black, away from the crop. */
                ((uint16_t*)pixels)[i] = x < 56 ? 0x8410 : 0;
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

/* A bad blit must discard its frame. The next frame must start clean. */
static bool rejectBadTints(const CgxTexture* image) {
    for (int i = 0; i < 4; ++i) {
        if (!cgxBegin()) {
            return false;
        }
        bool selected = cgxScreen(GFX_BOTTOM, true);
        bool accepted = cgxBlitTint(i == 0 ? NULL : image, 0, 0, i == 1 ? 0 : 8, 8,
                                    i == 2 ? 60 : 0, 0, 8, i == 3 ? -1 : 8, 0xff808080);
        if (cgxEnd() || !selected || accepted) {
            return false;
        }
    }
    return true;
}

/* Draw the samples during warmup only. Adjacent native blits share a draw. */
static bool drawTints(const CgxTexture* image) {
    for (int i = 0; i < TintCount; ++i) {
        int x = 236 + 8 * i;
        if (!cgxBlitTint(image, x, 136, 8, 8, 12, 9, 4, 4, tint[i]) ||
            !cgxBlitTint(image, x, 144, 8, 8, 56, 0, 8, 8, tint[i])) {
            return false;
        }
    }
    return cgxBlitTint(image, 236, 152, 8, 8, 48, 0, 8, 8, 0xffffffff) &&
           cgxBlit(image, false, 244, 152, 8, 8, 48, 0, 8, 8);
}

static bool checkTints(const uint16_t* data) {
    for (int i = 0; i < TintCount; ++i) {
        int x = 240 + 8 * i;
        if (pixel(data, x, 140) != tintedWhite[i] || pixel(data, x, 148) != 0) {
            return false;
        }
    }
    return pixel(data, 240, 156) == 0x8410 && pixel(data, 248, 156) == 0x8410;
}

static int check(gfxScreen_t lcd, bool* tintOk) {
    bool top = lcd == GFX_TOP;
    unsigned width = top ? 400 : 320, span = width - 144;
    u16 rows, columns;
    const uint16_t* data = (const uint16_t*)gfxGetFramebuffer(lcd, GFX_LEFT, &rows, &columns);
    if (!data || rows != 240 || columns != width ||
        R_FAILED(GSPGPU_InvalidateDataCache(data, width * 240 * sizeof(*data)))) {
        return 0;
    }
    if (tintOk) {
        *tintOk = checkTints(data);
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
    const bool rejected = ok && rejectBadTints(&bottom);
    bool tintOk = false;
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
        if (warmup) {
            ok = drawTints(&bottom) && ok;
        } else {
            ok = cgxRect(244, 182, 32, 8, tintOk && rejected ? 0xff83e63a : 0xff5050ff) && ok;
        }
        // The lower indicator reports the offscreen 65,536-pixel comparison.
        ok = cgxRect(244, 198, 32, 8, colors ? 0xff83e63a : 0xff5050ff) && ok;
        ok = cgxEnd() && cgxWait(-1) && ok;
        gspWaitForVBlank();
        /* gfxGetFramebuffer returns the next back buffer after the swap. */
        if (ok && warmup && --warmup == 0) {
            upper = check(GFX_TOP, NULL);
            lower = check(GFX_BOTTOM, &tintOk);
        }
    }
    cgxWait(-1);
    cgxTextureFree(&bottom);
    cgxTextureFree(&top);
    cgxShutdown();
    gfxExit();
    return ok && colors && tintOk && rejected && upper == Pass && lower == Pass ? 0 : 1;
}
