#include <citrogx/snes/scanline.h>
#include <string.h>

// Independent per-pixel reference for the window truth tables.
static bool expectedMask(int x, CgxSnesWindow a, CgxSnesWindow b, unsigned op) {
    bool p = (a.left <= x && x <= a.right) != a.inverted;
    bool q = (b.left <= x && x <= b.right) != b.inverted;
    if (!a.enabled || !b.enabled) {
        return (a.enabled && p) || (b.enabled && q);
    }
    const bool results[] = {p || q, p && q, p != q, p == q};
    return results[op];
}

static bool checkWindows(void) {
    const int16_t cases[][4] = {
        {-4, 8, 5, 14}, {2, 2, 2, 2}, {8, 3, 14, 4}, {15, 18, -11, -7},
        {-20, 3, 4, 25}, {INT16_MIN, INT16_MAX, -5, -4}, {2, 17, 4, 8}
    };
    for (unsigned k = 0; k < sizeof(cases) / sizeof(cases[0]); ++k) {
        for (unsigned flags = 0; flags < 16; ++flags) {
            CgxSnesWindow a = {cases[k][0], cases[k][1], (flags & 2) != 0, (flags & 1) != 0};
            CgxSnesWindow b = {cases[k][2], cases[k][3], (flags & 8) != 0, (flags & 4) != 0};
            for (unsigned op = 0; op < 4; ++op) {
                CgxSnesSpans spans = cgxSnesWindows(-9, 18, a, b, (CgxSnesWindowOp)op);
                if (!spans.count || spans.count > 5 || spans.edges[0] != -9 ||
                    spans.edges[spans.count] != 18 || (spans.mask >> spans.count)) {
                    return false;
                }
                if (k == 0 && (flags & 10) == 10 && spans.count != 5) {
                    return false;
                }
                for (unsigned i = 0; i < spans.count; ++i) {
                    if (spans.edges[i] >= spans.edges[i + 1]) {
                        return false;
                    }
                    bool masked = (spans.mask & (1u << i)) != 0;
                    for (int x = spans.edges[i]; x < spans.edges[i + 1]; ++x) {
                        if (masked != expectedMask(x, a, b, op)) {
                            return false;
                        }
                    }
                }
            }
        }
    }
    CgxSnesWindow empty = {0, 0, false, false};
    return cgxSnesWindows(7, 7, empty, empty, CgxSnesWindowOr).count == 0;
}

// Each tile has an asymmetric ramp. The upper and lower bytes of each
// word describe different positions in the two arrays.
static uint16_t words[CgxSnesMode7Words];

static uint8_t texel(unsigned tile, unsigned x, unsigned y) {
    return (uint8_t)(1 + 37 * tile + 7 * (x % 8) + 11 * (y % 8));
}

static uint8_t mapped(unsigned x, unsigned y) {
    return texel(13 * ((x % 1024) / 8) + 17 * ((y % 1024) / 8), x, y);
}

static bool checkTransforms(void) {
    CgxSnesMode7 p = {0};
    p.a = p.d = 256;
    uint8_t row[32];
    for (unsigned flips = 0; flips < 4; ++flips) {
        p.flipX = (flips & 1) != 0;
        p.flipY = (flips & 2) != 0;
        if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 17, NULL, -8, row, sizeof(row))) {
            return false;
        }
        for (int x = -8; x < 24; ++x) {
            if (row[x + 8] != mapped(p.flipX ? 255 - x : x, p.flipY ? 238 : 17)) {
                return false;
            }
        }
    }

    p.flipX = p.flipY = false;
    p.a = 128;
    p.b = 64;
    p.c = -128;
    p.centerX = 10;
    p.centerY = 4;
    p.scrollX = 14;
    p.scrollY = 6;
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 2, NULL, 0, row, 12)) {
        return false;
    }
    for (int x = 0; x < 12; ++x) {
        if (row[x] != mapped((26 + x) / 2, (12 - x) / 2)) {
            return false;
        }
    }

    // Truncating each product separately gives origins (-128,384) in 8.8.
    p.a = 63;
    p.b = -63;
    p.c = 129;
    p.d = 191;
    p.centerX = p.centerY = 0;
    p.scrollX = p.scrollY = 1;
    return cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 1, NULL, 0, row, 4) &&
           row[0] == mapped(-1, 1) && row[2] == mapped(-1, 2) && row[3] == mapped(0, 3);
}

static bool checkOutside(void) {
    CgxSnesMode7 p = {0};
    p.a = p.d = 256;
    p.scrollX = 8191; // -1
    uint8_t row[16];
    p.outside = CgxSnesOutsideTransparent;
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 3, NULL, 0, row, 2) ||
        row[0] != 0 || row[1] != mapped(0, 3)) {
        return false;
    }
    p.outside = CgxSnesOutsideFill;
    p.fillTile = 19;
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 3, NULL, 1024, row, 2) ||
        row[0] != mapped(1023, 3) || row[1] != texel(19, 0, 3)) {
        return false;
    }
    p.borderWidth = 9;
    p.borderHeight = 4;
    p.borderTile = 83;
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 3, NULL, 0, row, 11) ||
        row[0] != texel(83, 7, 3) || row[9] != mapped(8, 3) || row[10] != texel(83, 1, 3) ||
        !cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 4, NULL, 1, row, 1) ||
        row[0] != texel(83, 0, 4)) {
        return false;
    }
    p.borderWidth = p.borderHeight = 0;
    p.scrollX = 1024;
    p.centerY = -2048;
    // Positive scroll deltas retain only ten bits. The negative center
    // leaves Y outside the map even though its scroll is zero.
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 2, NULL, 0, row, 1) ||
        row[0] != texel(19, 0, 2)) {
        return false;
    }
    p.centerY = 0;
    return cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 2, NULL, 0, row, 1) &&
           row[0] == mapped(0, 2);
}

static bool checkMosaic(void) {
    CgxSnesMode7 p = {0};
    p.a = p.d = 256;
    p.mosaic = 4;
    CgxSnesWindow cut = {2, 4, true, false}, off = {0, 0, false, false};
    CgxSnesSpans spans = cgxSnesWindows(-5, 12, cut, off, CgxSnesWindowOr);
    uint8_t row[24];
    memset(row, 255, sizeof(row));
    if (!cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 5, &spans, -8, row, sizeof(row))) {
        return false;
    }
    for (int x = -8; x < 16; ++x) {
        bool hidden = x < -5 || (x >= 2 && x < 5) || x >= 12;
        int source = x == -5 ? -5 : x < 0 ? -4 : x < 2 ? 0 : x < 8 ? 5 : 8;
        if (row[x + 8] != (hidden ? 0 : mapped(source, 4))) {
            return false;
        }
    }
    memset(row, 99, sizeof(row));
    if (cgxSnesMode7Row(&p, words, CgxSnesMode7Words - 1, 1, NULL, 0, row, 1) ||
        cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 1, &spans, -8, row, 19)) {
        return false;
    }
    spans.count = 6;
    return !cgxSnesMode7Row(&p, words, CgxSnesMode7Words, 1, &spans, -8, row, sizeof(row)) &&
           row[0] == 99;
}

bool checkSnesScanline(void) {
    for (unsigned i = 0; i < CgxSnesMode7Words; ++i) {
        uint8_t tile = (uint8_t)((i % 128) * 13 + (i / 128) * 17);
        words[i] = tile | (texel(i / 64, i % 8, (i / 8) % 8) << 8);
    }
    return checkWindows() && checkTransforms() && checkOutside() && checkMosaic();
}
