// Word transfers for CPU-owned staging buffers and dirty atlas uploads.
#ifndef CITROGX_SNES_TRANSFERS_H
#define CITROGX_SNES_TRANSFERS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

// Copy contiguous source words into a row or a strided column. Strides
// are in words. Source and destination must not overlap. Reject the whole
// request on overflow. The source may be unaligned and contains count words.
// This helper never wraps at the end of the buffer.
static inline bool cgxSnesCopyWords(uint16_t* dst, size_t capacity, size_t first, size_t stride,
                                    const void* src, size_t count) {
    if (!count) return true;
    if (!dst || !src || !stride || first >= capacity || capacity > SIZE_MAX / sizeof(*dst) ||
        count - 1 > (capacity - 1 - first) / stride) {
        return false;
    }
    if (stride == 1) {
        memcpy(dst + first, src, count * sizeof(*dst));
    } else {
        const uint8_t* bytes = (const uint8_t*)src;
        for (size_t i = 0; i < count; ++i) {
            memcpy(&dst[first + i * stride], bytes + 2 * i, 2);
        }
    }
    return true;
}

// Fill the same layout from a single word, as for a repeated tile.
static inline bool cgxSnesFillWords(uint16_t* dst, size_t capacity, size_t first, size_t stride,
                                    uint16_t value, size_t count) {
    if (!count) return true;
    if (!dst || !stride || first >= capacity || capacity > SIZE_MAX / sizeof(*dst) ||
        count - 1 > (capacity - 1 - first) / stride) {
        return false;
    }
    for (size_t i = 0; i < count; ++i) {
        dst[first + i * stride] = value;
    }
    return true;
}

// Replace a single byte of each word, retaining the other byte. Use the
// low lane for map cells and the high lane for Mode 7 palette indices.
static inline bool cgxSnesCopyLane(uint16_t* dst, size_t capacity, size_t first, size_t stride,
                                   const uint8_t* src, size_t count, bool high) {
    if (!count) return true;
    if (!dst || !src || !stride || first >= capacity || capacity > SIZE_MAX / sizeof(*dst) ||
        count - 1 > (capacity - 1 - first) / stride) {
        return false;
    }
    const unsigned keep = high ? 255u : 0xff00u;
    for (size_t i = 0; i < count; ++i) {
        uint16_t* word = &dst[first + i * stride];
        *word = (uint16_t)((*word & keep) | ((unsigned)src[i] << (high ? 8 : 0)));
    }
    return true;
}

// Consume a bitset with ceil(slots / 32) words. Bit zero of word zero
// denotes slot zero. Submit each maximal run of adjacent slots once.
// Clear only successful runs. Stop on failure and leave that run and all
// following runs pending for retry. The callback must not edit the bitset.
typedef bool (*CgxSnesUpload)(void* context, unsigned first, unsigned count);
static inline bool cgxSnesUploadDirty(uint32_t* bits, unsigned slots, CgxSnesUpload upload,
                                      void* context) {
    if (!slots) return true;
    if (!bits || !upload) return false;
    for (unsigned i = 0; i < slots;) {
        uint32_t word = bits[i / 32] & (UINT32_MAX << (i & 31));
        if (!word) {
            if (slots - i <= 32 - (i & 31)) break;
            i += 32 - (i & 31);
            continue;
        }
        unsigned first = (i & ~31u) + (unsigned)__builtin_ctz(word);
        if (first >= slots) break;
        i = first;
        while (i < slots && (bits[i / 32] & (1u << (i & 31)))) ++i;
        if (!upload(context, first, i - first)) return false;
        while (first < i) {
            unsigned count = 32 - (first & 31);
            if (count > i - first) count = i - first;
            bits[first / 32] &= ~((UINT32_MAX >> (32 - count)) << (first & 31));
            first += count;
        }
    }
    return true;
}
#endif
