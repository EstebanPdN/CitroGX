/* Sixteen 64 x 64 tiles. X selects the first color and its alpha bit,
 * Y selects the second. Every channel sees every pair of five-bit values. */
#include <citrogx/raster.h>
#include <citrogx/rgb5.h>

enum { Side = 64, Width = 4 * Side, Modes = 16 };

typedef struct {
    uint32_t input[2][Side * Side];
    CgxRasterVertex tile[Modes][6];
    uint16_t output[Width * Width];
} Samples;

static uint32_t texel(unsigned coordinate, unsigned greenMask) {
    unsigned level = coordinate % 32;
    unsigned rgb = (level << 24) | ((level ^ greenMask) << 16) | ((31 - level) << 8);
    /* Bias each multiple of eight by one. Alpha gates are 127 and 255. */
    return (rgb << 3) | 0x01010100u | (coordinate < 32 ? 127u : 255u);
}

static void generate(Samples* data) {
    for (unsigned i = 0; i < Side * Side; ++i) {
        data->input[0][i] = texel(i % Side, 21);
        data->input[1][i] = texel(i / Side, 10);
    }
    const unsigned corners[] = {0, 1, 3, 0, 3, 2};
    for (unsigned mode = 0; mode < Modes; ++mode) {
        for (unsigned i = 0; i < 6; ++i) {
            int dx = corners[i] & 1, dy = corners[i] >> 1;
            int x = Side * (mode % 4 + dx), y = Side * (mode / 4 + dy);
            data->tile[mode][i] = (CgxRasterVertex){
                x, y, 1, 1, 4096 * dx, 4096 * (1 - dy), 255, 255, 255, 255};
        }
    }
}

/* Reference arithmetic uses the original integers. For half sums, divide
 * before saturating so that 31 + 31 becomes 31. */
static int channel(int a, int b, unsigned mode, bool enabled, bool halve) {
    if (mode & CGX_RGB5_BLACK) {
        a = 0;
    }
    if (!enabled || (mode & CGX_RGB5_BYPASS)) {
        return a;
    }
    int value = (mode & CGX_RGB5_SUBTRACT) ? a - b : a + b;
    if (halve && (mode & CGX_RGB5_HALF)) {
        value /= 2;
    }
    return value < 0 ? 0 : value > 31 ? 31 : value;
}

static bool matches(const Samples* data) {
    unsigned errors = 0;
    for (unsigned y = 0; y < Width; ++y) {
        for (unsigned x = 0; x < Width; ++x) {
            unsigned mode = (y / Side) * 4 + x / Side;
            int a = x & 31, b = y & 31;
            bool enabled = (x & 32) != 0, halve = (y & 32) != 0;
            int r = channel(a, b, mode, enabled, halve);
            int g = channel(a ^ 21, b ^ 10, mode, enabled, halve);
            int blue = channel(31 - a, 31 - b, mode, enabled, halve);
            uint16_t expected = (r << 11) | (g << 6) | (blue << 1) | 1;
            errors += data->output[y * Width + x] != expected;
        }
    }
    return errors == 0;
}

static bool render(Samples* data, CgxTexture* a, CgxTexture* b, CgxTexture* target, bool rounded) {
    const unsigned input = GX_BUFFER_DIM(Side, Side), output = GX_BUFFER_DIM(Width, Width);
    const unsigned upload = GX_TRANSFER_OUT_TILED(1) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                            GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8);
    const unsigned download = GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB5A1) |
                              GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB5A1);
    if (!cgxBegin()) {
        return false;
    }
    bool ok = cgxTransfer(data->input[0], input, a->data, input, upload) &&
              cgxTransfer(data->input[1], input, b->data, input, upload) &&
              cgxTarget(target, NULL, Width, Width, true);
    for (unsigned mode = 0; ok && mode < Modes; ++mode) {
        CgxMaterial material = cgxRgb5(mode, rounded);
        ok = cgxDraw(&material, a, b, data->tile[mode], 6);
    }
    if (ok) {
        ok = cgxTransfer(target->data, output, data->output, output, download);
    }
    bool submitted = cgxEnd();
    return cgxWait(-1) && submitted && ok &&
           R_SUCCEEDED(GSPGPU_InvalidateDataCache(data->output, sizeof(data->output)));
}

bool checkRgb5(void) {
    CgxTexture a = {0}, b = {0}, target = {0};
    Samples* data = linearMemAlign(sizeof(Samples), 128);
    if (!data) {
        return false;
    }
    generate(data);
    bool ok = cgxTextureInit(&a, Side, Side, GPU_RGBA8, true) &&
              cgxTextureInit(&b, Side, Side, GPU_RGBA8, true) &&
              cgxTextureInit(&target, Width, Width, GPU_RGBA5551, true) &&
              R_SUCCEEDED(GSPGPU_FlushDataCache(data, sizeof(*data))) &&
              render(data, &a, &b, &target, false);
    /* Only a pixel mismatch justifies the second quantization policy. */
    if (ok && !matches(data)) {
        ok = render(data, &a, &b, &target, true) && matches(data);
    }
    cgxTextureFree(&target);
    cgxTextureFree(&b);
    cgxTextureFree(&a);
    linearFree(data);
    return ok;
}
