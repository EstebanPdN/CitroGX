#ifndef CITROGX_GBA_ASSETS_H
#define CITROGX_GBA_ASSETS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Convert a packed little-endian reference to a byte offset at import.
 * Keep banks relocatable. The application supplies the base and length.
 * The result identifies data only and must never be called as code. */
static inline bool cgxGbaAssetOffset(const uint8_t* field, uint32_t base, size_t bankBytes,
                                     size_t required, uint32_t* offset) {
    if (!field || !offset || !required || required > bankBytes) {
        return false;
    }
    const uint32_t address = (uint32_t)field[0] | (uint32_t)field[1] << 8 | (uint32_t)field[2] << 16 |
                             (uint32_t)field[3] << 24;
    if (address < base || address - base > bankBytes - required) {
        return false;
    }
    *offset = address - base;
    return true;
}

/* Copy whole 16- or 32-bit units. Map scrolls can overlap. Use this with
 * ordinary memory, never MMIO. Device synchronization belongs to the caller. */
static inline bool cgxGbaCopy(void* dst, size_t capacity, const void* src, size_t available,
                              size_t units, unsigned unitBytes) {
    if ((unitBytes != 2 && unitBytes != 4) || units > capacity / unitBytes ||
        units > available / unitBytes || (units && (!dst || !src))) {
        return false;
    }
    if (units) {
        memmove(dst, src, units * unitBytes);
    }
    return true;
}

static inline bool cgxGbaFill(void* dst, size_t capacity, uint32_t value, size_t units,
                              unsigned unitBytes) {
    if ((unitBytes != 2 && unitBytes != 4) || units > capacity / unitBytes || (units && !dst)) {
        return false;
    }
    if (!units) {
        return true;
    }
    uint8_t* bytes = (uint8_t*)dst;
    if (!value) {
        memset(dst, 0, units * unitBytes);
        return true;
    }
    const uint8_t pattern[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16),
                                (uint8_t)(value >> 24)};
    for (size_t i = 0; i < units; ++i) {
        memcpy(bytes + i * unitBytes, pattern, unitBytes);
    }
    return true;
}

/* Expand a type-0x10 LZ stream to a caller-owned buffer at import. Source
 * and destination must be disjoint. Discard any partial output on failure.
 * Exact byte length, no padding. Zero-size extended streams are unsupported. */
static inline bool cgxGbaUnpackLz10(void* dst, size_t capacity, const uint8_t* src, size_t available,
                                    size_t* written) {
    if (!written) {
        return false;
    }
    *written = 0;
    if (!src || !dst || available < 4 || src[0] != 0x10) {
        return false;
    }
    const size_t length = src[1] | (size_t)src[2] << 8 | (size_t)src[3] << 16;
    if (!length || length > capacity) {
        return false;
    }
    uint8_t* out = (uint8_t*)dst;
    size_t at = 4, n = 0;
    while (n < length) {
        if (at == available) {
            return false;
        }
        const uint8_t flags = src[at++];
        for (unsigned bit = 128; bit && n < length; bit >>= 1) {
            if (at == available) {
                return false;
            }
            if (!(flags & bit)) {
                out[n++] = src[at++];
                continue;
            }
            if (available - at < 2) {
                return false;
            }
            const unsigned pair = (unsigned)src[at] << 8 | src[at + 1];
            at += 2;
            const unsigned back = 1 + (pair & 4095), run = 3 + (pair >> 12);
            if (back > n || run > length - n) {
                return false;
            }
            /* A run may repeat its own prefix. Each individual copy ends at or
             * before its destination, and the next copy can use the new bytes. */
            size_t left = run;
            while (left) {
                const size_t chunk = left < back ? left : back;
                memcpy(out + n, out + n - back, chunk);
                n += chunk;
                left -= chunk;
            }
        }
    }
    *written = n;
    return true;
}
#endif
