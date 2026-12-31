#ifndef CITROGX_GBA_TILES_H
#define CITROGX_GBA_TILES_H

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Texel offset inside one PICA200 8 by 8 tile. Row zero is the first row in memory. */
static inline uint8_t cgxGbaMorton(unsigned x, unsigned y) {
    static const uint8_t spread[8] = {0, 1, 4, 5, 16, 17, 20, 21};
    return (uint8_t)(spread[x & 7u] + 2u * spread[y & 7u]);
}

/* GBA red occupies the low five bits. The caller supplies the opacity separately. */
static inline uint16_t cgxGbaRgba5551(uint16_t bgr, bool opaque) {
    unsigned r = bgr & 31u, g = (bgr >> 5) & 31u, b = (bgr >> 10) & 31u;
    return (uint16_t)((r << 11) | (g << 6) | (b << 1) | (unsigned)opaque);
}

/* Convert one bank of 16 or 256 entries. In-place conversion is permitted. */
static inline bool cgxGbaPalette(uint16_t* out, const uint16_t* bgr, unsigned count) {
    if (!out || !bgr || (count != 16 && count != 256)) {
        return false;
    }
#if defined(__3DS__) && defined(__ARMEL__) && !defined(CITROGX_SCALAR)
    // Two disjoint 16-bit lanes. Load before storing so in-place conversion works.
    for (unsigned i = 0; i < count; i += 2) {
        uint32_t pair;
        memcpy(&pair, bgr + i, sizeof pair);
        pair = ((pair & 0x001f001fu) << 11) | ((pair & 0x03e003e0u) << 1) |
               ((pair & 0x7c007c00u) >> 9) | 0x00010001u;
        memcpy(out + i, &pair, sizeof pair);
    }
    out[0] = 0;
#else
    out[0] = 0;
    for (unsigned i = 1; i < count; ++i) {
        out[i] = cgxGbaRgba5551(bgr[i], true);
    }
#endif
    return true;
}

/* Write 64 RGBA5551 texels from 32 packed bytes (low nibble first) or 64 bytes.
 * Supply one converted palette. Color index zero is always transparent.
 * Return true if any texel is opaque. Do not overlap the input and output buffers. */
static inline bool cgxGbaTile4(uint16_t* out, const uint8_t* packed, const uint16_t* rgba16) {
    unsigned bits = 0;
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; x += 2) {
            unsigned pair = *packed++;
            unsigned a = pair & 15u, b = pair >> 4;
            unsigned at = cgxGbaMorton(x, y);
            out[at] = a ? rgba16[a] : 0;
            out[at + 1] = b ? rgba16[b] : 0;
            bits |= out[at] | out[at + 1];
        }
    }
    return (bits & 1u) != 0;
}

static inline bool cgxGbaTile8(uint16_t* out, const uint8_t* packed, const uint16_t* rgba256) {
    unsigned bits = 0;
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned i = *packed++;
            uint16_t texel = i ? rgba256[i] : 0;
            out[cgxGbaMorton(x, y)] = texel;
            bits |= texel;
        }
    }
    return (bits & 1u) != 0;
}

/* Decode directly from the source palette when no converted bank is cached. */
static inline bool cgxGbaTile8Bgr(uint16_t* out, const uint8_t* packed, const uint16_t* bgr256) {
    unsigned bits = 0;
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned i = *packed++;
            out[cgxGbaMorton(x, y)] = i ? cgxGbaRgba5551(bgr256[i], true) : 0;
            bits |= i;
        }
    }
    return bits != 0;
}

#ifdef __cplusplus
}
#endif
#endif
