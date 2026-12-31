// CPU preparation of window spans and Mode 7 palette indices.
#ifndef CITROGX_SNES_SCANLINE_H
#define CITROGX_SNES_SCANLINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Both ends are inclusive. Signed bounds allow extensions to either side.
// An enabled window with left > right is empty before inversion.
typedef struct {
    int16_t left, right;
    bool enabled, inverted;
} CgxSnesWindow;

typedef enum {
    CgxSnesWindowOr,
    CgxSnesWindowAnd,
    CgxSnesWindowXor,
    CgxSnesWindowXnor
} CgxSnesWindowOp;

// Span i covers [edges[i], edges[i+1]). Bit i of mask is the combined
// window value. Keep every distinct edge even if two spans have equal masks.
typedef struct {
    int16_t edges[6];
    uint8_t count, mask;
} CgxSnesSpans;

// Partition [first,end). No spans for an empty interval. A disabled window
// does not participate. With both disabled the mask is zero.
CgxSnesSpans cgxSnesWindows(int16_t first, int16_t end, CgxSnesWindow a,
                            CgxSnesWindow b, CgxSnesWindowOp op);

typedef enum {
    CgxSnesOutsideWrap,
    CgxSnesOutsideTransparent,
    CgxSnesOutsideFill
} CgxSnesOutside;

typedef struct {
    int16_t a, b, c, d; // Signed 8.8 matrix, in row order.
    int16_t centerX, centerY, scrollX, scrollY; // Low 13 bits, signed.
    bool flipX, flipY; // Reflect the screen coordinate about 127.5.
    uint8_t mosaic; // 0 or 1 for one sample per pixel, otherwise 2..16.
    CgxSnesOutside outside; // Outside the 1024 x 1024 pixel map.
    uint8_t fillTile;
    // Optional inner rectangle anchored at (0,0), in pixels. Outside
    // this rectangle use borderTile even beyond the map. Set both sizes
    // to zero to disable the border. Both fill modes retain local tile UV.
    uint16_t borderWidth, borderHeight;
    uint8_t borderTile;
} CgxSnesMode7;

enum { CgxSnesMode7Words = 128 * 128 };

// Each input word holds a map entry in its low byte and an index in its
// high byte. The map has 128 x 128 entries. The 256 tiles have 8 x 8 indices
// each. Both use row order. Supply at least CgxSnesMode7Words words.
//
// Sample at screen y = line. Write width bytes starting at screen x = first.
// The output must be separate from all inputs. Pass NULL for spans to draw
// the full row. Masked pixels and margins outside the spans receive zero.
// Mosaic blocks start on multiples of mosaic in screen space. A clipped
// block samples its first visible pixel. The next block retains its phase.
// Return false without writing for invalid sizes, modes, pointers or spans.
bool cgxSnesMode7Row(const CgxSnesMode7* plane, const uint16_t* words, size_t wordCount,
                     uint16_t line, const CgxSnesSpans* spans, int16_t first,
                     uint8_t* output, size_t width);

#ifdef __cplusplus
}
#endif

#endif
