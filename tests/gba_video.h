#ifndef CITROGX_TEST_GBA_VIDEO_H
#define CITROGX_TEST_GBA_VIDEO_H

#include <citrogx/gba/video.h>
#include <citrogx/gba/tiles.h>

/* Keep these checks active in release builds and on the console. */
static unsigned checkGbaVideo(void) {
    if (cgxGbaRgba5551(31, true) != 0xf801 || cgxGbaRgba5551(0x03e0, true) != 0x07c1 ||
        cgxGbaRgba5551(0x7c00, true) != 0x003f || cgxGbaRgba5551(0xffff, false) != 0xfffe) {
        return __LINE__;
    }
    uint16_t colors[256], palette[256], tile[64], other[64];
    uint8_t indices[64], pairs[32];
    for (unsigned i = 0; i < 256; ++i) {
        colors[i] = (uint16_t)(i * 101u);
    }
    if (!cgxGbaPalette(palette, colors, 256) || cgxGbaPalette(palette, colors, 17)) {
        return __LINE__;
    }
    palette[0] = 0xffff; /* Index zero still has to disappear. */
    for (unsigned i = 0; i < 64; ++i) {
        indices[i] = (uint8_t)(i * 17u);
    }
    for (unsigned i = 0; i < 32; ++i) {
        pairs[i] = (uint8_t)((i & 15u) | ((15u - (i & 15u)) << 4));
    }
    if (!cgxGbaTile4(tile, pairs, palette) || !cgxGbaTile8(other, indices, palette)) {
        return __LINE__;
    }
    /* Deinterleave each memory address back to a raster coordinate. */
    for (unsigned i = 0; i < 64; ++i) {
        unsigned x = (i & 1u) + ((i >> 1) & 2u) + ((i >> 2) & 4u);
        unsigned y = ((i >> 1) & 1u) + ((i >> 2) & 2u) + ((i >> 3) & 4u);
        unsigned pixel = x + 8 * y;
        unsigned pen = (pixel / 2) % 16;
        unsigned ink = (pixel & 1u) ? 15 - pen : pen;
        if (cgxGbaMorton(x, y) != i || tile[i] != (ink ? palette[ink] : 0) ||
            other[i] != (pixel ? palette[(17u * pixel) % 256] : 0)) {
            return __LINE__;
        }
    }
    if (!cgxGbaTile8Bgr(tile, indices, colors) || memcmp(tile, other, sizeof(tile))) {
        return __LINE__;
    }
    memset(indices, 0, sizeof(indices));
    if (cgxGbaTile8(tile, indices, palette) || cgxGbaTile4(other, indices, palette)) {
        return __LINE__;
    }
    for (unsigned i = 0; i < 64; ++i) {
        if (tile[i] || other[i]) {
            return __LINE__;
        }
    }

    uint8_t io[CGX_GBA_ROW_BYTES] = {0}, rows[3 * CGX_GBA_ROW_BYTES];
    uint16_t display[3];
    int32_t x2[3], y2[3], x3[3], y3[3];
    io[0] = 2;
    io[1] = 12; /* Enable both affine backgrounds. */
    io[0x21] = 1;
    io[0x22] = 128;
    io[0x23] = 255;
    io[0x27] = 1;
    io[0x28] = 128;
    io[0x29] = 1;
    io[0x2d] = io[0x2e] = io[0x2f] = 255;
    io[0x32] = 32;
    io[0x36] = 240;
    io[0x37] = 255;
    io[0x3b] = 8;
    io[0x3c] = io[0x3d] = io[0x3e] = 255;
    io[0x3f] = 7;
    CgxGbaMatrix matrix;
    if (!cgxGbaReadMatrix(io, 2, &matrix) || matrix.pa != 256 || matrix.pb != -128 || matrix.pc != 0 ||
        matrix.pd != 256 || matrix.x != 384 || matrix.y != -256 || cgxGbaReadMatrix(io, 1, &matrix) ||
        cgxGbaAffineSample(255, -256, 1) != -1 || cgxGbaAffineSample(-256, -128, 2) != -2) {
        return __LINE__;
    }
    memset(rows, 0xa5, sizeof(rows));
    if (!cgxGbaCaptureRows(io, 3, NULL, rows, display, x2, y2, x3, y3) || display[2] != 0x0c02 ||
        memcmp(io, rows, sizeof(io)) || rows[sizeof(io)] != 0xa5 || x2[0] != 384 || x2[2] != 128 ||
        y2[2] != 256 || x3[0] != -134217728 || x3[2] != -134217664 || y3[0] != 134217727 ||
        y3[2] != 134217695) {
        return __LINE__;
    }

    /* A repeated store reloads the origin. The unaffected background still advances. */
    const uint16_t matrices[] = {
        256, 64, 0,   32, 512, 0,   256, 0,  256,    64,     0, 32,
        512, 0,  256, 0,  256, 128, 0,   32, 0xff80, 0x0fff, 0, 0,
    };
    CgxGbaRows patch = {matrices, 0x20, 8};
    if (!cgxGbaCaptureRows(io, 3, &patch, rows, display, x2, y2, x3, y3) || x2[1] != 512 ||
        y2[1] != 256 || x2[2] != -128 || y2[2] != 0 || x3[2] != -134217664 || io[0x22] != 128 ||
        rows[0x22] != 64) {
        return __LINE__;
    }
    const uint16_t vertical[] = {512, 0, 512, 0, 768, 0};
    patch.values = vertical;
    patch.offset = 0x3c;
    patch.halfwords = 2;
    if (!cgxGbaCaptureRows(io, 3, &patch, rows, display, NULL, NULL, x3, y3) || y3[1] != 512 ||
        y3[2] != 768 || x3[1] != -134217696) {
        return __LINE__;
    }
    const uint16_t windows[] = {0x0208, 0x0810, 0x1020};
    patch.values = windows;
    patch.offset = 0x40;
    patch.halfwords = 1;
    if (!cgxGbaCaptureRows(io, 3, &patch, rows, display, x2, y2, NULL, NULL) || io[0x40] != 32 ||
        rows[CGX_GBA_ROW_BYTES + 0x40] != 16 || x2[2] != 128) {
        return __LINE__;
    }
    patch.offset = 0x54;
    patch.halfwords = 2;
    if (cgxGbaCaptureRows(io, 3, &patch, rows, display, x2, y2, NULL, NULL) ||
        cgxGbaCaptureRows(io, 3, NULL, rows, display, NULL, y2, NULL, NULL) ||
        cgxGbaCaptureRows(io, 0, NULL, rows, display, x2, y2, NULL, NULL) || rows[0x40] != 8 ||
        io[0x54] != 0) {
        return __LINE__;
    }

    if (!cgxGbaWindowContains(4, 230, 12, 240) || !cgxGbaWindowContains(230, 230, 12, 240) ||
        cgxGbaWindowContains(12, 230, 12, 240) || cgxGbaWindowContains(5, 5, 5, 240) ||
        !cgxGbaWindowContains(159, 100, 240, 160) || cgxGbaWindowContains(160, 100, 240, 160)) {
        return __LINE__;
    }
    /* An interval past the last line is empty. It does not turn into the whole screen. */
    for (unsigned i = 0; i < 256; ++i) {
        if (cgxGbaWindowContains(i, 245, 250, 240) || cgxGbaWindowContains(i, 200, 220, 160) ||
            cgxGbaWindowContains(i, 150, 250, 160) != (i >= 150 && i < 160)) {
            return __LINE__;
        }
    }
    io[1] = 0xe0;
    io[0x40] = 50;
    io[0x41] = 20;
    io[0x42] = 80;
    io[0x43] = 24;
    io[0x44] = 30;
    io[0x45] = 10;
    io[0x46] = 50;
    io[0x47] = 0;
    io[0x48] = 1;
    io[0x49] = 2;
    io[0x4a] = 4;
    io[0x4b] = 8;
    if (cgxGbaWindowMask(io, 25, 15, 240, 160, true) != 1 ||
        cgxGbaWindowMask(io, 50, 15, 240, 160, true) != 2 ||
        cgxGbaWindowMask(io, 80, 15, 240, 160, true) != 8 ||
        cgxGbaWindowMask(io, 25, 50, 240, 160, false) != 4 ||
        cgxGbaMosaicSize(0xb720, true, true) != 12 || cgxGbaMosaicSize(0xb720, false, true) != 3 ||
        cgxGbaMosaic(47, 12) != 36 || cgxGbaMosaic(47, 1) != 47) {
        return __LINE__;
    }

    /* Both vertical directions overlap. Leave the last column in place. */
    uint16_t map[12] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
    const uint16_t down[12] = {0, 1, 2, 3, 0, 1, 2, 7, 4, 5, 6, 11};
    const uint16_t up[12] = {0, 1, 2, 7, 4, 5, 6, 11, 4, 5, 6, 11};
    if (!cgxGbaMoveRows(map, 12, 4, 0, 4, 3, 2) || memcmp(map, down, sizeof(map)) ||
        cgxGbaMoveRows(map, 12, 4, 0, 4, 4, SIZE_MAX) || cgxGbaMoveRows(map, 12, 5, 0, 4, 4, 2) ||
        memcmp(map, down, sizeof(map)) || !cgxGbaMoveRows(map, 12, 0, 4, 4, 4, 2) ||
        memcmp(map, up, sizeof(map))) {
        return __LINE__;
    }

    uint16_t oam[512] = {0};
    CgxGbaObject obj;
    oam[4] = 0x77fb;
    oam[5] = 0xffff;
    oam[6] = 0x9bfe;
    oam[499] = 256;
    oam[503] = 0xff80;
    oam[507] = 128;
    oam[511] = 512;
    if (!cgxGbaReadObject(oam, 1, 240, 160, false, &obj) || obj.x != -1 || obj.y != -5 ||
        obj.width != 64 || obj.height != 32 || obj.boundsWidth != 128 || obj.boundsHeight != 64 ||
        obj.hflip || obj.vflip || !obj.affine || !obj.doubleSize || !obj.bpp8 || !obj.mosaic ||
        obj.pa != 256 || obj.pb != -128 || obj.pc != 128 || obj.pd != 512 || obj.palette != 9 ||
        obj.priority != 2 || obj.mode != 1 || obj.baseTile != 1022) {
        return __LINE__;
    }
    oam[0] = 0x80e8;
    oam[1] = 0x70f0;
    if (!cgxGbaReadObject(oam, 0, 266, 240, false, &obj) || obj.x != 240 || obj.y != 232 ||
        obj.width != 8 || obj.height != 32 || !obj.hflip || !obj.vflip || obj.affine ||
        !cgxGbaReadObject(oam, 0, 266, 240, true, &obj) || obj.y != -24) {
        return __LINE__;
    }
    /* A box of 128 lines wraps from line 129. A smaller box waits for the end of the screen. */
    for (unsigned y = 0; y < 256; ++y) {
        oam[0] = (uint16_t)(0x0300 | y);
        oam[1] = 0xc000;
        if (!cgxGbaReadObject(oam, 0, 240, 160, false, &obj) || obj.boundsHeight != 128 ||
            obj.y != (y > 128 ? (int)y - 256 : (int)y)) {
            return __LINE__;
        }
        oam[0] = (uint16_t)y;
        if (!cgxGbaReadObject(oam, 0, 240, 160, false, &obj) || obj.boundsHeight != 64 ||
            obj.y != (y >= 160 ? (int)y - 256 : (int)y)) {
            return __LINE__;
        }
    }
    oam[0] = 0x0200;
    if (cgxGbaReadObject(oam, 0, 240, 160, false, &obj) ||
        cgxGbaReadObject(oam, 128, 240, 160, false, &obj)) {
        return __LINE__;
    }
    return 0;
}

#endif
