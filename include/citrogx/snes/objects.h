// Native object preparation for ports using two-word OAM entries.
#ifndef CITROGX_SNES_OBJECTS_H
#define CITROGX_SNES_OBJECTS_H

#include <stdbool.h>
#include <stdint.h>

enum { CGX_SNES_OBJECTS = 128, CGX_SNES_OAM_WORDS = 272 };

typedef struct {
    uint16_t x;          // Unsigned nine-bit position before camera adjustment.
    uint8_t y, large;
    uint16_t attr;       // Tile, bank, palette, priority and flips.
} CgxSnesObject;

// The high table packs four pairs of X-high and size bits in each byte.
// Supply the full table and an index in 0..127. Hidden Y is a port policy.
static inline CgxSnesObject cgxSnesObject(const uint16_t* oam, unsigned index) {
    const unsigned xy = oam[index * 2];
    const unsigned pair = oam[256 + (index >> 3)] >> (2 * (index & 7));
    CgxSnesObject obj = {(uint16_t)((xy & 255) | ((pair & 1) << 8)),
                         (uint8_t)(xy >> 8), (uint8_t)((pair >> 1) & 1), oam[index * 2 + 1]};
    return obj;
}

// Square dimensions used by the source-port renderer. Entries 6 and 7
// follow the port's square approximation. For rectangular objects supply
// width and height separately to the functions below.
static inline unsigned cgxSnesObjectSize(unsigned mode, bool large) {
    static const uint8_t smallSide[8] = {8, 8, 8, 16, 16, 32, 16, 16};
    static const uint8_t largeSide[8] = {16, 32, 64, 32, 64, 64, 32, 32};
    return large ? largeSide[mode & 7] : smallSide[mode & 7];
}

static inline int cgxSnesObjectX(CgxSnesObject obj, int16_t offset, unsigned extra) {
    // Wrap around the expanded picture instead of exposing the seam at X=256.
    int side = (int)(extra & 127);
    return (int)((obj.x + offset + 256 - side) & 511) - 256 + side;
}

static inline unsigned cgxSnesObjectRow(CgxSnesObject obj, unsigned y, int16_t offset) {
    return (y - obj.y - (unsigned)offset) & 255;
}

typedef struct {
    unsigned objects, columns;
} CgxSnesLineBudget;

// Start once per scanline. A port can disable the 32-object / 34-column limits.
static inline CgxSnesLineBudget cgxSnesLineBudget(bool unlimited) {
    CgxSnesLineBudget b = {unlimited ? 128u : 32u, unlimited ? 1024u : 34u};
    return b;
}

// Visit objects in priority order. Return one bit per accepted eight-pixel
// column, in screen order. The input row precedes vertical flipping.
// The visible interval is [left, right). Supply multiples of eight up to 64.
static inline uint8_t cgxSnesObjectColumns(CgxSnesLineBudget* budget, int x, unsigned row,
                                           unsigned width, unsigned height, int left, int right) {
    if (!budget || !budget->objects || !budget->columns || row >= height || !width ||
        width > 64 || height > 64 || ((width | height) & 7) || left >= right ||
        (int64_t)x + width <= left) {
        return 0;
    }
    // A sprite beyond the right edge can consume an object slot without
    // consuming a column. Clip partially visible columns only after counting.
    --budget->objects;
    unsigned mask = 0;
    for (unsigned i = 0; i < width / 8 && budget->columns; ++i) {
        const int64_t start = (int64_t)x + 8 * i;
        if (start < right && start + 8 > left) {
            mask |= 1u << i;
            --budget->columns;
        }
    }
    return (uint8_t)mask;
}

typedef struct {
    uint16_t address;   // Word offset in a 32K-word tile store.
    uint16_t depth;     // Unsigned priority before conversion to vertex Z.
    uint8_t palette;    // First color in the 256-entry palette.
    uint8_t row;        // Row within the unflipped tile.
    bool flipX, flipY, arithmetic;
} CgxSnesObjectTile;

// Supply a visible row and an accepted column number (0..7). Flipping
// reverses both the order of tiles and the pixels inside each tile.
static inline CgxSnesObjectTile cgxSnesObjectTile(CgxSnesObject obj, unsigned column,
                                                  unsigned row, unsigned width, unsigned height,
                                                  uint16_t bank0, uint16_t bank1) {
    const unsigned a = obj.attr;
    const bool h = (a & 0x4000) != 0, v = (a & 0x8000) != 0;
    const unsigned tileX = h ? width / 8 - 1 - column : column;
    const unsigned tileY = v ? (height - 1 - row) / 8 : row / 8;
    // Rows and columns repeat inside the table of 16 x 16 tiles.
    const unsigned tile = ((a + tileY * 16) & 0xf0) + ((a + tileX) & 15);
    const unsigned bank = (a & 256) ? bank1 : bank0;
    const unsigned palette = (a >> 9) & 7;
    const unsigned priority = (a >> 12) & 3;
    CgxSnesObjectTile out = {
        (uint16_t)((bank + tile * 16) & 0x7fff),
        (uint16_t)(0x2400u + priority * 0x4000u + (palette < 4 ? 0x200u : 0)),
        (uint8_t)(128 + palette * 16), (uint8_t)(row & 7), h, v, palette >= 4
    };
    return out;
}

#endif
