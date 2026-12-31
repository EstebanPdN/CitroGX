// SNES planar tiles and 8 x 8 background maps. All addresses count 16-bit
// words. Supply the low byte of each pair of bit planes in bits 0 to 7.
#ifndef CITROGX_SNES_TILES_H
#define CITROGX_SNES_TILES_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint16_t number;
    uint8_t palette;
    bool high, flipX, flipY;
} CgxSnesTile;

static inline CgxSnesTile cgxSnesTileAttributes(uint16_t entry) {
    CgxSnesTile tile = {(uint16_t)(entry & 1023), (uint8_t)((entry >> 10) & 7),
                        (entry & 0x2000) != 0, (entry & 0x4000) != 0, (entry & 0x8000) != 0};
    return tile;
}

// 2 and 4 bpp use a group of four or sixteen colors. 8 bpp uses all 256.
static inline unsigned cgxSnesPaletteBase(unsigned palette, unsigned bpp) {
    return bpp == 4 ? (palette & 7) * 16 : bpp == 2 ? (palette & 7) * 4 : 0;
}

// Wrap negative coordinates as well as positive ones. Set large independently
// for each axis to select 64 tiles instead of 32.
static inline unsigned cgxSnesScroll(int pixel, uint16_t scroll, bool large) {
    return ((unsigned)pixel + scroll) & (large ? 511u : 255u);
}

// Input x and y are scrolled pixel coordinates. Each 32 x 32 tile page
// occupies 1024 words. Horizontal pages precede the next row of pages.
static inline uint16_t cgxSnesMapAddress(uint16_t base, unsigned x, unsigned y, bool wide, bool tall) {
    unsigned page = wide && (x & 256) ? 1 : 0;
    if (tall && (y & 256)) {
        page += wide ? 2 : 1;
    }
    const unsigned cell = (y & 248) * 4 + ((x >> 3) & 31);
    return (uint16_t)((base + 1024 * page + cell) & 0x7fff);
}

// Use 2, 4 or 8 bpp. A pair of planes occupies eight words.
static inline uint16_t cgxSnesTileAddress(uint16_t base, unsigned number, unsigned bpp) {
    return (uint16_t)((base + (number & 1023) * (4 * bpp)) & 0x7fff);
}

// Layer 0, 1 or 2 selects BG1, BG2 or BG3. Larger depths win. Set
// bg3Front for Mode 1 with the BG3 priority bit set. An invalid layer
// returns zero. Shift right once for the signed z of CgxRasterVertex.
static inline uint16_t cgxSnesMode1Depth(unsigned layer, bool high, bool bg3Front) {
    if (layer > 2) {
        return 0;
    }
    unsigned rank = layer == 2 ? (high ? (bg3Front ? 15 : 3) : 1) : (high ? 12 : 8) - layer;
    return (uint16_t)((rank << 12) | (layer << 8));
}

// BGR555 to a native RGBA8 texture word. The value 8*n+1 in each channel
// preserves the bias required by the two-plane RGB5 arithmetic material.
static inline uint32_t cgxSnesRgba8(uint16_t bgr555, uint8_t alpha) {
    const uint32_t c = bgr555;
    return ((c & 31) << 27) | ((c & 0x3e0) << 14) | ((c & 0x7c00) << 1) | 0x01010100u | alpha;
}

// Gather one bit from each byte of four planes. The high byte of the
// product sums four different powers of two, with no carry from below.
static inline unsigned cgxSnesPlaneNibble(uint32_t planes, unsigned bit) {
    const uint32_t column = (planes >> (bit & 7)) & 0x01010101u;
    return (uint32_t)(column * 0x01020408u) >> 24;
}

// Read a single palette index. Supply 4*bpp consecutive words for one tile.
// Return transparent index zero for invalid coordinates, input or depth.
static inline uint8_t cgxSnesTileIndex(const uint16_t* tile, unsigned bpp, unsigned x, unsigned y,
                                       bool flipX, bool flipY) {
    if (!tile || x >= 8 || y >= 8 || (bpp != 2 && bpp != 4 && bpp != 8)) {
        return 0;
    }
    const unsigned row = flipY ? 7 - y : y;
    const unsigned bit = flipX ? x : 7 - x;
    uint32_t low = tile[row];
    if (bpp > 2) {
        low |= (uint32_t)tile[row + 8] << 16;
    }
    unsigned index = cgxSnesPlaneNibble(low, bit);
    if (bpp == 8) {
        const uint32_t high = tile[row + 16] | ((uint32_t)tile[row + 24] << 16);
        index |= cgxSnesPlaneNibble(high, bit) << 4;
    }
    return (uint8_t)index;
}

// Decode one unflipped tile for reuse in an atlas. Supply 4*bpp words,
// 2^bpp colors and a separate output of 64 RGBA8 words in Morton order.
// Index zero always produces zero. The optional visible flag reports any
// nonzero index. An invalid argument returns false without writing output.
static inline bool cgxSnesDecodeTile(const uint16_t* tile, unsigned bpp, const uint16_t* palette,
                                     uint32_t* output, bool* visible) {
    if (!tile || !palette || !output || (bpp != 2 && bpp != 4 && bpp != 8)) {
        return false;
    }
    static const uint8_t spread[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    uint32_t colors[16];
    colors[0] = 0;
    if (bpp != 8) {
        for (unsigned i = 1; i < (1u << bpp); ++i) {
            colors[i] = cgxSnesRgba8(palette[i], 255);
        }
    }
    uint32_t used = 0;
    for (unsigned y = 0; y < 8; ++y) {
        uint32_t low = tile[y], high = 0;
        if (bpp > 2) {
            low |= (uint32_t)tile[y + 8] << 16;
        }
        if (bpp == 8) {
            high = tile[y + 16] | ((uint32_t)tile[y + 24] << 16);
        }
        used |= low | high;
        uint32_t* row = output + 2 * spread[y];
        for (unsigned x = 0; x < 8; ++x) {
            unsigned index = cgxSnesPlaneNibble(low, 7 - x);
            if (bpp == 8) {
                index |= cgxSnesPlaneNibble(high, 7 - x) << 4;
                row[spread[x]] = index ? cgxSnesRgba8(palette[index], 255) : 0;
            } else {
                row[spread[x]] = colors[index];
            }
        }
    }
    if (visible) {
        *visible = used != 0;
    }
    return true;
}

#ifdef __cplusplus
}
#endif
#endif
