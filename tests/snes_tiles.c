/* Synthetic tile and map data only. The reference builds planes one bit
 * at a time and interleaves x/y bits independently of the decoder. */
#include <citrogx/snes/tiles.h>
#include <stddef.h>

static unsigned morton(unsigned x, unsigned y) {
    unsigned address = 0;
    for (int i = 2; i >= 0; --i) {
        address = 4 * address + ((x >> i) & 1) + 2 * ((y >> i) & 1);
    }
    return address;
}

static unsigned pattern(unsigned x, unsigned y, unsigned bpp) {
    return (x + y * 8) * 173 % (1u << bpp);
}

static bool checkDepth(unsigned bpp) {
    uint16_t tile[32] = {0}, palette[256];
    uint32_t pixels[64];
    bool visible = false;
    for (unsigned i = 0; i < (1u << bpp); ++i) {
        palette[i] = (i & 31) + 32 * (i >> 3) + 1024 * (31 - (i & 31));
    }
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned index = pattern(x, y, bpp);
            for (unsigned bit = 0; bit < bpp; ++bit) {
                tile[8 * (bit / 2) + y] |= ((index >> bit) & 1) << (7 - x + 8 * (bit % 2));
            }
        }
    }
    if (!cgxSnesDecodeTile(tile, bpp, palette, pixels, &visible) || !visible) {
        return false;
    }
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            for (unsigned flip = 0; flip < 4; ++flip) {
                bool h = flip & 1, v = flip & 2;
                unsigned wanted = pattern(h ? 7 - x : x, v ? 7 - y : y, bpp);
                if (cgxSnesTileIndex(tile, bpp, x, y, h, v) != wanted) {
                    return false;
                }
            }
            unsigned i = pattern(x, y, bpp);
            uint32_t r = 8 * (i % 32) + 1, g = 8 * (i / 8) + 1, b = 249 - 8 * (i % 32);
            uint32_t wanted = i ? (r << 24) | (g << 16) | (b << 8) | 255 : 0;
            if (pixels[morton(x, y)] != wanted) {
                return false;
            }
        }
    }
    return true;
}

static bool checkMap(void) {
    const CgxSnesTile tile = cgxSnesTileAttributes(0xf555);
    if (tile.number != 0x155 || tile.palette != 5 || !tile.high || !tile.flipX || !tile.flipY ||
        cgxSnesPaletteBase(tile.palette, 2) != 20 || cgxSnesPaletteBase(tile.palette, 4) != 80 ||
        cgxSnesPaletteBase(tile.palette, 8) != 0) {
        return false;
    }
    const uint16_t low[] = {0x8000, 0x7100, 0x1200};
    const uint16_t high[] = {0xc000, 0xb100, 0xf200};
    for (unsigned i = 0; i < 3; ++i) {
        if (cgxSnesMode1Depth(i, false, true) != low[i] || cgxSnesMode1Depth(i, true, true) != high[i]) {
            return false;
        }
    }
    if (cgxSnesMode1Depth(2, true, false) != 0x3200 || cgxSnesMode1Depth(3, true, true)) {
        return false;
    }
    /* The first tile on each page, both single-axis maps and a bank wrap. */
    return cgxSnesScroll(-8, 7, false) == 255 && cgxSnesScroll(-8, 7, true) == 511 &&
           cgxSnesScroll(400, 128, true) == 16 &&
           cgxSnesMapAddress(0x1000, 15, 9, false, false) == 0x1021 &&
           cgxSnesMapAddress(0, 255, 255, false, false) == 1023 &&
           cgxSnesMapAddress(0, 256, 256, false, false) == 0 &&
           cgxSnesMapAddress(0, 256, 256, false, true) == 1024 &&
           cgxSnesMapAddress(0, 256, 256, true, false) == 1024 &&
           cgxSnesMapAddress(0, 0, 256, true, true) == 2048 &&
           cgxSnesMapAddress(0, 256, 256, true, true) == 3072 &&
           cgxSnesMapAddress(0x7400, 263, 259, true, true) == 0 &&
           cgxSnesTileAddress(0x7ff0, 1, 4) == 0 && cgxSnesTileAddress(0, 3, 2) == 24 &&
           cgxSnesTileAddress(0, 7, 8) == 224;
}

bool checkSnesTiles(void) {
    uint16_t blank[8] = {0}, colors[4] = {0x7fff, 0, 0, 0};
    uint32_t output[64] = {1};
    bool visible = true;
    if (cgxSnesDecodeTile(blank, 3, colors, output, &visible) || output[0] != 1 || !visible ||
        cgxSnesDecodeTile(NULL, 2, colors, output, NULL) ||
        !cgxSnesDecodeTile(blank, 2, colors, output, &visible) || visible) {
        return false;
    }
    for (unsigned i = 0; i < 64; ++i) {
        if (output[i]) {
            return false;
        }
    }
    return cgxSnesRgba8(0, 127) == 0x0101017fu && cgxSnesRgba8(0xffff, 255) == 0xf9f9f9ffu &&
           cgxSnesTileIndex(blank, 2, 8, 0, false, false) == 0 &&
           checkDepth(2) && checkDepth(4) && checkDepth(8) && checkMap();
}
