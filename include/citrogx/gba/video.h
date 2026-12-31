#ifndef CITROGX_GBA_VIDEO_H
#define CITROGX_GBA_VIDEO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { CGX_GBA_LINES = 160, CGX_GBA_ROW_BYTES = 96 };

/* One contiguous field per scanline. The offset is in bytes from DISPCNT.
 * Supply lines * halfwords little-endian halfwords in row order. */
typedef struct {
    const uint16_t* values;
    unsigned offset, halfwords;
} CgxGbaRows;

typedef struct {
    int16_t pa, pb, pc, pd; /* Signed 8.8 matrix. */
    int32_t x, y;           /* Signed 20.8 reference. */
} CgxGbaMatrix;

static inline uint16_t cgxGbaLoad16(const uint8_t* p) {
    return (uint16_t)(p[0] | (unsigned)p[1] << 8);
}

static inline int16_t cgxGbaSigned16(uint16_t word) {
    return (int16_t)((int)(word ^ 0x8000u) - 32768);
}

static inline int32_t cgxGbaReference(const uint8_t* p) {
    uint32_t value = cgxGbaLoad16(p) | (uint32_t)(cgxGbaLoad16(p + 2) & 4095u) << 16;
    return (int32_t)(value ^ 0x08000000u) - 0x08000000;
}

static inline bool cgxGbaReadMatrix(const uint8_t* io, unsigned bg, CgxGbaMatrix* out) {
    if (!io || !out || (bg != 2 && bg != 3)) {
        return false;
    }
    const uint8_t* p = io + 16u * bg;
    out->pa = cgxGbaSigned16(cgxGbaLoad16(p));
    out->pb = cgxGbaSigned16(cgxGbaLoad16(p + 2));
    out->pc = cgxGbaSigned16(cgxGbaLoad16(p + 4));
    out->pd = cgxGbaSigned16(cgxGbaLoad16(p + 6));
    out->x = cgxGbaReference(p + 8);
    out->y = cgxGbaReference(p + 12);
    return true;
}

/* Use the horizontal step PA or PC. Round towards minus infinity. */
static inline int32_t cgxGbaAffineSample(int32_t origin, int16_t step, int position) {
    int64_t value = origin + (int64_t)step * position;
    const int64_t pixel = (value < 0 ? value - 255 : value) / 256;
    if (pixel < INT32_MIN) {
        return INT32_MIN;
    }
    return pixel > INT32_MAX ? INT32_MAX : (int32_t)pixel;
}

/* A write to either half of a reference reloads it, even if its value repeats.
 * PB and PD advance the two origins after the line has been sampled. */
static inline void cgxGbaOrigins(const uint8_t* rows, unsigned lines, const CgxGbaRows* patch,
                                 unsigned bg, int32_t* x, int32_t* y) {
    unsigned base = bg * 16u;
    unsigned start = patch ? patch->offset : 0;
    unsigned end = patch ? start + 2u * patch->halfwords : 0;
    bool writeX = start < base + 12 && end > base + 8;
    bool writeY = start < base + 16 && end > base + 12;
    int32_t u = cgxGbaReference(rows + base + 8);
    int32_t v = cgxGbaReference(rows + base + 12);
    for (unsigned line = 0; line < lines; ++line) {
        const uint8_t* row = rows + (patch ? line * CGX_GBA_ROW_BYTES : 0);
        unsigned control = cgxGbaLoad16(row);
        unsigned mode = control & 7u;
        bool enabled =
            (control & (0x100u << bg)) != 0 && (bg == 2 ? (mode >= 1 && mode <= 5) : mode == 2);
        if (writeX) {
            u = cgxGbaReference(row + base + 8);
        }
        if (writeY) {
            v = cgxGbaReference(row + base + 12);
        }
        x[line] = enabled ? u : 0;
        y[line] = enabled ? v : 0;
        u += cgxGbaSigned16(cgxGbaLoad16(row + base + 2));
        v += cgxGbaSigned16(cgxGbaLoad16(row + base + 6));
    }
}

/* Capture a register bank and a table of per-line writes. io holds 96 bytes.
 * Allocate lines * 96 bytes for rows and lines entries for each output vector.
 * With a null patch only rows[0..95] is written and applies to every scanline.
 * Omit either matrix by setting both its output pointers to NULL. Disabled
 * layers have zero origins. After capture io contains the final written field.
 * Inputs and outputs must be disjoint. Invalid arguments leave them untouched. */
static inline bool cgxGbaCaptureRows(uint8_t* io, unsigned lines, const CgxGbaRows* patch,
                                     uint8_t* rows, uint16_t* dispcnt, int32_t* x2, int32_t* y2,
                                     int32_t* x3, int32_t* y3) {
    if (!io || !rows || !dispcnt || !lines || lines > CGX_GBA_LINES || ((x2 == NULL) != (y2 == NULL)) ||
        ((x3 == NULL) != (y3 == NULL))) {
        return false;
    }
    if (patch) {
        /* BLDY is the last video halfword, at byte 0x54. */
        if (!patch->values || !patch->halfwords || (patch->offset & 1u) || patch->offset > 0x54 ||
            patch->halfwords > (0x56u - patch->offset) / 2u) {
            return false;
        }
        unsigned bytes = patch->halfwords * 2u;
        const uint8_t* src = (const uint8_t*)patch->values;
        for (unsigned line = 0; line < lines; ++line) {
            uint8_t* dst = rows + line * CGX_GBA_ROW_BYTES;
            memcpy(dst, io, CGX_GBA_ROW_BYTES);
            const uint8_t* field = src + line * bytes;
            /* Let the compiler inline the frequent scalar and matrix writes. */
            if (bytes == 2) {
                memcpy(dst + patch->offset, field, 2);
            } else if (bytes == 16) {
                memcpy(dst + patch->offset, field, 16);
            } else {
                memcpy(dst + patch->offset, field, bytes);
            }
            dispcnt[line] = cgxGbaLoad16(dst);
        }
        memcpy(io + patch->offset, src + (lines - 1) * bytes, bytes);
    } else {
        memcpy(rows, io, CGX_GBA_ROW_BYTES);
        uint16_t control = cgxGbaLoad16(io);
        for (unsigned line = 0; line < lines; ++line) {
            dispcnt[line] = control;
        }
    }
    if (x2) {
        cgxGbaOrigins(rows, lines, patch, 2, x2, y2);
    }
    if (x3) {
        cgxGbaOrigins(rows, lines, patch, 3, x3, y3);
    }
    return true;
}

/* Move rows within one tile map. All offsets and extents count 16-bit entries.
 * Copy the last row first when the destination starts later in the same map.
 * Check both rectangles before changing any entry. */
static inline bool cgxGbaMoveRows(uint16_t* map, size_t capacity, size_t dst, size_t src, size_t pitch,
                                  size_t columns, size_t rows) {
    size_t last = dst > src ? dst : src;
    if (!map || !rows || !columns || columns > pitch || capacity > SIZE_MAX / sizeof(*map) ||
        last > capacity || columns > capacity - last ||
        rows - 1 > (capacity - last - columns) / pitch) {
        return false;
    }
    if (pitch == columns || rows == 1) {
        memmove(map + dst, map + src, rows * columns * sizeof(*map));
    } else {
        for (size_t i = 0; i < rows; ++i) {
            size_t delta = (dst > src ? rows - 1 - i : i) * pitch;
            memmove(map + dst + delta, map + src + delta, columns * sizeof(*map));
        }
    }
    return true;
}

/* Test a half-open window. Wrap a reversed interval across the screen edge. */
static inline bool cgxGbaWindowContains(unsigned position, unsigned start, unsigned end,
                                        unsigned limit) {
    if (position >= limit || start == end) {
        return false;
    }
    /* Do not clamp the end. An interval past the limit is empty, not reversed. */
    return start > end ? (position >= start || position < end) : (position >= start && position < end);
}

/* Return the BG0..3, OBJ and effects enable bits. The caller supplies the
 * object-window coverage for this pixel after testing sprite transparency. */
static inline uint8_t cgxGbaWindowMask(const uint8_t* io, unsigned x, unsigned y, unsigned width,
                                       unsigned height, bool objectWindow) {
    if (!io || x >= width || y >= height) {
        return 0;
    }
    unsigned enabled = cgxGbaLoad16(io) >> 13;
    if (!enabled) {
        return 63;
    }
    for (unsigned i = 0; i < 2; ++i) {
        const uint8_t* axis = io + 0x40 + 2 * i;
        if ((enabled & (1u << i)) && cgxGbaWindowContains(x, axis[1], axis[0], width) &&
            cgxGbaWindowContains(y, axis[5], axis[4], height)) {
            return io[0x48 + i] & 63u;
        }
    }
    return io[objectWindow && (enabled & 4u) ? 0x4b : 0x4a] & 63u;
}

/* Each MOSAIC nibble stores the block size minus one. */
static inline unsigned cgxGbaMosaicSize(uint16_t mosaic, bool object, bool vertical) {
    unsigned shift = (object ? 8u : 0u) + (vertical ? 4u : 0u);
    return 1u + ((mosaic >> shift) & 15u);
}

static inline unsigned cgxGbaMosaic(unsigned position, unsigned blockSize) {
    return blockSize > 1 ? position - position % blockSize : position;
}

typedef struct {
    int x, y, width, height, boundsWidth, boundsHeight;
    uint16_t baseTile;
    uint8_t priority, palette, mode, index;
    bool affine, bpp8, hflip, vflip, doubleSize, mosaic;
    int16_t pa, pb, pc, pd;
} CgxGbaObject;

/* oam has 128 records of four host-order halfwords. Choose the wrap thresholds
 * of the logical viewport, usually 240 and 160. A known negative Y takes
 * precedence. Return false for a hidden sprite or a reserved shape or mode. */
static inline bool cgxGbaReadObject(const uint16_t* oam, unsigned index, unsigned wrapX, unsigned wrapY,
                                    bool negativeY, CgxGbaObject* out) {
    if (!oam || !out || index >= 128 || !wrapX || !wrapY || wrapX > 512 || wrapY > 256) {
        return false;
    }
    const uint16_t* p = oam + 4 * index;
    unsigned shape = p[0] >> 14, size = p[1] >> 14;
    unsigned transform = (p[0] >> 8) & 3u, mode = (p[0] >> 10) & 3u;
    if (transform == 2 || shape == 3 || mode == 3) {
        return false;
    }
    /* High and low nibbles give width and height in 8-pixel tiles. */
    static const uint8_t sizes[] = {0x11, 0x22, 0x44, 0x88, 0x21, 0x41,
                                    0x42, 0x84, 0x12, 0x14, 0x24, 0x48};
    unsigned shapeSize = sizes[4 * shape + size];
    unsigned x = p[1] & 511u, y = p[0] & 255u;
    out->x = (int)x - (x >= wrapX ? 512 : 0);
    out->width = (int)(shapeSize >> 4) * 8;
    out->height = (int)(shapeSize & 15u) * 8;
    out->affine = (transform & 1u) != 0;
    out->doubleSize = transform == 3;
    out->boundsWidth = out->width * (out->doubleSize ? 2 : 1);
    out->boundsHeight = out->height * (out->doubleSize ? 2 : 1);
    /* On the GBA a box of 128 lines wraps from Y = 129, before the end of the screen. */
    out->y = (int)y - (negativeY || y >= wrapY || (wrapY <= 160 && y + (unsigned)out->boundsHeight > 256)
                           ? 256 : 0);
    out->index = (uint8_t)index;
    out->mode = (uint8_t)mode;
    out->mosaic = (p[0] & 0x1000u) != 0;
    out->bpp8 = (p[0] & 0x2000u) != 0;
    out->hflip = !out->affine && (p[1] & 0x1000u);
    out->vflip = !out->affine && (p[1] & 0x2000u);
    out->priority = (uint8_t)((p[2] >> 10) & 3u);
    out->baseTile = p[2] & 1023u;
    out->palette = (uint8_t)(p[2] >> 12);
    if (out->affine) {
        const uint16_t* coefficients = oam + 16 * ((p[1] >> 9) & 31u) + 3;
        out->pa = cgxGbaSigned16(coefficients[0]);
        out->pb = cgxGbaSigned16(coefficients[4]);
        out->pc = cgxGbaSigned16(coefficients[8]);
        out->pd = cgxGbaSigned16(coefficients[12]);
    } else {
        out->pa = out->pd = 256;
        out->pb = out->pc = 0;
    }
    return true;
}

#ifdef __cplusplus
}
#endif
#endif
