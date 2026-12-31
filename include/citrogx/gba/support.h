#ifndef CITROGX_GBA_SUPPORT_H
#define CITROGX_GBA_SUPPORT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Convert a libctru HID mask to active-low KEYINPUT. Merge the digital
 * Circle Pad directions into the D-pad bits before excluding reserved keys.
 * reserved uses GBA bit positions, e.g. bit 0 for A. */
static inline uint16_t cgxGbaKeyInput(uint32_t keys, uint16_t reserved) {
    const uint32_t pressed = keys | ((keys >> 24) & 0xf0u);
    return (uint16_t)((~pressed | reserved) & 0x3ffu);
}

typedef struct {
    int32_t quotient, remainder;
} CgxGbaDivision;

/* Truncate towards zero. The port convention for a zero divisor is two
 * zeros. Explicitly wrap INT32_MIN / -1 without invoking signed overflow. */
static inline CgxGbaDivision cgxGbaDivMod(int32_t dividend, int32_t divisor) {
    CgxGbaDivision result = {0, 0};
    if (dividend == INT32_MIN && divisor == -1) {
        result.quotient = INT32_MIN;
    } else if (divisor) {
        result.quotient = dividend / divisor;
        result.remainder = dividend % divisor;
    }
    return result;
}

/* Integer square root. Each trial fits in 16 bits, including for UINT32_MAX. */
static inline uint16_t cgxGbaSqrt(uint32_t value) {
    uint32_t root = 0;
    for (unsigned bit = 0x8000u; bit; bit >>= 1) {
        const uint32_t trial = root | bit;
        if (trial * trial <= value) {
            root = trial;
        }
    }
    return (uint16_t)root;
}

/* Import MP2K duration fields for native track blocks. Supply a bitmap
 * of validated explicit duration sites, one bit per source byte, LSB first.
 * Running status belongs to the compiled block. No pitch, velocity or sample
 * data is copied. Discard partial output on failure. */
static inline bool cgxGbaTrackDurations(uint8_t* ticks, size_t capacity, const uint8_t* source,
                                        size_t bytes, const uint8_t* sites, size_t siteBytes) {
    if (!ticks || !source || !sites || bytes > capacity || bytes / 8 + (bytes % 8 != 0) > siteBytes) {
        return false;
    }
    static const uint8_t longer[] = {28, 30, 32, 36, 40, 42, 44, 48, 52, 54, 56, 60,
                                     64, 66, 68, 72, 76, 78, 80, 84, 88, 90, 92, 96};
    for (size_t i = 0; i < bytes; ++i) {
        if ((sites[i >> 3] & (1u << (i & 7))) == 0) {
            ticks[i] = 0;
            continue;
        }
        const unsigned value = source[i];
        const unsigned index = value >= 207 ? value - 207 : value - 128;
        if (index > 48) {
            return false;
        }
        ticks[i] = index <= 24 ? (uint8_t)index : longer[index - 25];
    }
    return true;
}
#endif
