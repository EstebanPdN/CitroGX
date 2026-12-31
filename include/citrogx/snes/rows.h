// Convert frame inputs to direct values for a range of rows. No register
// addresses, HDMA byte stream or instruction dispatch are needed at draw time.
#ifndef CITROGX_SNES_ROWS_H
#define CITROGX_SNES_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint16_t window1, window2; // Inclusive left and right in low and high bytes.
    uint16_t x1, x2, x3, y3;
    int16_t scaleX, scaleY, mapX;
    uint8_t mapPrev, scrollPrev, scrollPrev2;
} CgxSnesRow;

// Each table starts at row zero. A shorter table holds its last value.
// NULL leaves the incoming state unchanged. Use input arrays disjoint
// from the output. Pass a zero count if both sources are absent.
typedef struct {
    const uint16_t *window1, *window2;
    size_t windowRows;
    const uint16_t *scroll1, *scroll2;
    size_t scrollRows;
    const uint16_t *scaleX, *scaleY;
    size_t scaleRows;
    int16_t cameraX; // Subtract from both background scrolls.
    uint16_t split, splitX; // First line of the HUD, one-based. Zero disables it.
} CgxSnesTracks;

// For a row with a custom override, apply this step first and carry
// the returned state forward. The track pointers obey the same bounds
// as cgxSnesRows. This function performs no validation.
static inline CgxSnesRow cgxSnesRowAt(unsigned y, CgxSnesRow row, const CgxSnesTracks* tracks) {
    if (y < tracks->windowRows) {
        if (tracks->window1) row.window1 = tracks->window1[y];
        if (tracks->window2) row.window2 = tracks->window2[y];
    }
    if (y < tracks->scrollRows) {
        if (tracks->scroll1) {
            unsigned s = tracks->scroll1[y];
            row.x1 = (s - tracks->cameraX) & 1023;
            row.mapX = (int16_t)(s & 8191);
            row.mapPrev = row.scrollPrev = row.scrollPrev2 = (uint8_t)(s >> 8);
        }
        if (tracks->scroll2) {
            unsigned s = tracks->scroll2[y];
            row.x2 = (s - tracks->cameraX) & 1023;
            row.scrollPrev = row.scrollPrev2 = (uint8_t)(s >> 8);
        }
    }
    if (y < tracks->scaleRows) {
        if (tracks->scaleX) {
            row.scaleX = (int16_t)tracks->scaleX[y];
            row.mapPrev = (uint8_t)(tracks->scaleX[y] >> 8);
        }
        if (tracks->scaleY) {
            row.scaleY = (int16_t)tracks->scaleY[y];
            row.mapPrev = (uint8_t)(tracks->scaleY[y] >> 8);
        }
    }
    if (y + 1 == tracks->split) {
        row.x3 = tracks->splitX & 1023;
        row.y3 = row.scrollPrev = 0;
        row.scrollPrev2 = (uint8_t)(tracks->splitX >> 8);
    }
    return row;
}

// Writes height visible rows and one post-frame state. Input order is
// windows, scrolls, affine coefficients, then the HUD split. A split can
// occur on the final state. The caller can apply further game-specific
// overrides to the resulting array. No output changes on invalid dimensions.
static inline bool cgxSnesRows(CgxSnesRow* out, size_t capacity, unsigned height,
                               CgxSnesRow initial, const CgxSnesTracks* tracks) {
    if (!out || !tracks || !height || height > 256 || capacity <= height) {
        return false;
    }
    CgxSnesRow row = initial;
    for (unsigned y = 0; y <= height; ++y) {
        row = cgxSnesRowAt(y, row, tracks);
        out[y] = row;
    }
    return true;
}

// Bits in clip and prevent select outside (1) and inside (2). Index the
// sixteen cgxRgb5 materials. A blank pixel clips A and bypasses arithmetic.
// The hardware does not halve the result where it forces the main screen to black.
static inline unsigned cgxSnesComposition(bool subtract, bool half, unsigned clip,
                                          unsigned prevent, bool inside, bool blank) {
    const unsigned bit = inside ? 2 : 1;
    const bool black = (clip & bit) != 0;
    return blank ? 12u : (unsigned)subtract | (half && !black ? 2u : 0u) |
                         (black ? 4u : 0u) | ((prevent & bit) ? 8u : 0u);
}

// Four-bit display intensity to a vertex tint for cgxBlitTint.
static inline uint32_t cgxSnesBrightness(unsigned level, bool blank) {
    return 0xff000000u | (blank ? 0u : (level & 15u) * 0x111111u);
}

#endif
