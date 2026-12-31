#ifndef CITROGX_GBA_GEOMETRY_H
#define CITROGX_GBA_GEOMETRY_H

#include <citrogx/canvas.h>
#include <citrogx/gba/video.h>
#include <stddef.h>

/* tile is a map tile number for a background and a 32-byte slot for an object.
 * x and y are coordinates inside that tile after wrapping and flips. */
typedef struct {
    unsigned tile, palette, x, y;
} CgxGbaSample;

/* map points to the selected screen base. Text maps consist of one, two
 * or four 32x32 blocks. sizeCode contains the two high bits of BGCNT. */
static inline bool cgxGbaTextSample(const uint8_t* map, size_t bytes, unsigned sizeCode, bool bpp8,
                                    int x, int y, CgxGbaSample* out) {
    if (!map || !out || sizeCode > 3) {
        return false;
    }
    const unsigned wide = 1u + (sizeCode & 1u);
    const unsigned tall = 1u + (sizeCode >> 1);
    const unsigned u = (unsigned)x & (wide * 256 - 1);
    const unsigned v = (unsigned)y & (tall * 256 - 1);
    const unsigned block = (v >> 8) * wide + (u >> 8);
    const unsigned cell = ((v >> 3) & 31u) * 32 + ((u >> 3) & 31u);
    const size_t at = block * 2048 + cell * 2;
    if (bytes < at + 2) {
        return false;
    }
    const unsigned entry = cgxGbaLoad16(map + at);
    out->tile = entry & 1023u;
    out->palette = bpp8 ? 0 : entry >> 12;
    out->x = (u & 7u) ^ ((entry & 1024u) ? 7u : 0u);
    out->y = (v & 7u) ^ ((entry & 2048u) ? 7u : 0u);
    return true;
}

/* For an affine background, supply integer coordinates after cgxGbaAffineSample.
 * A false result for an off-map sample means transparent when wrapping is off. */
static inline bool cgxGbaAffineTile(const uint8_t* map, size_t bytes, unsigned sizeCode, bool wrap,
                                    int x, int y, CgxGbaSample* out) {
    if (!map || !out || sizeCode > 3) {
        return false;
    }
    const unsigned side = 128u << sizeCode;
    if (!wrap && ((unsigned)x >= side || (unsigned)y >= side)) {
        return false;
    }
    const unsigned u = (unsigned)x & (side - 1), v = (unsigned)y & (side - 1);
    const size_t at = (v >> 3) * (side >> 3) + (u >> 3);
    if (at >= bytes) {
        return false;
    }
    out->tile = map[at];
    out->palette = 0;
    out->x = u & 7u;
    out->y = v & 7u;
    return true;
}

/* Coordinates relative to the top left of the object's bounding rectangle.
 * Sample the forward texture transform. A singular matrix is valid. */
static inline bool cgxGbaSpriteSample(const CgxGbaObject* obj, bool linear, int x, int y,
                                      CgxGbaSample* out) {
    if (!obj || !out || x < 0 || y < 0 || x >= obj->boundsWidth || y >= obj->boundsHeight ||
        obj->boundsWidth > 128 || obj->boundsHeight > 128 || obj->width < 8 || obj->width > 64 ||
        obj->height < 8 || obj->height > 64) {
        return false;
    }
    if (obj->affine) {
        const int rx = x - obj->boundsWidth / 2, ry = y - obj->boundsHeight / 2;
        x = obj->width / 2 + cgxGbaAffineSample(ry * obj->pb, obj->pa, rx);
        y = obj->height / 2 + cgxGbaAffineSample(ry * obj->pd, obj->pc, rx);
    } else {
        x = obj->hflip ? obj->width - 1 - x : x;
        y = obj->vflip ? obj->height - 1 - y : y;
    }
    if (x < 0 || y < 0 || x >= obj->width || y >= obj->height) {
        return false;
    }
    const unsigned slots = obj->bpp8 ? 2 : 1;
    const unsigned pitch = linear ? (unsigned)obj->width / 8 * slots : 32;
    /* Only the 2D mapping ignores the low bit of a 256-color tile. The 1,024 tiles repeat. */
    const unsigned first = linear ? obj->baseTile : obj->baseTile & ~(slots - 1);
    out->tile = (first + ((unsigned)y / 8) * pitch + ((unsigned)x / 8) * slots) & 1023u;
    out->palette = obj->bpp8 ? 0 : obj->palette;
    out->x = (unsigned)x & 7;
    out->y = (unsigned)y & 7;
    return true;
}

/* Square power-of-two atlas, measured in pixels. The caller assigns the slot.
 * Use a logical viewport, then let Canvas rotate the final LCD quad. */
static inline bool cgxGbaTileQuad(CgxVertex out[4], unsigned slot, unsigned side, bool flipX,
                                  bool flipY, CgxRect dst, unsigned width, unsigned height, float z) {
    if (!out || !width || !height || side < 8 || side > 1024 || (side & (side - 1)) ||
        slot >= side * side / 64 || !(z >= -1 && z <= 0)) {
        return false;
    }
    const unsigned row = side / 8, du = 4096 / row;
    const float sx = 2.0f / (float)width, sy = 2.0f / (float)height;
    for (unsigned i = 0; i < 4; ++i) {
        const bool right = i == 1 || i == 2;
        const bool bottom = i >= 2;
        out[i].x = (dst.x + (right ? dst.w : 0)) * sx - 1.0f;
        out[i].y = 1.0f - (dst.y + (bottom ? dst.h : 0)) * sy;
        out[i].z = z;
        out[i].u = (int16_t)((slot % row + (right != flipX)) * du);
        out[i].v = (int16_t)(4096 - (slot / row + (bottom != flipY)) * du);
    }
    return true;
}
#endif
