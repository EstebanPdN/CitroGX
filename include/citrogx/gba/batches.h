#ifndef CITROGX_GBA_BATCHES_H
#define CITROGX_GBA_BATCHES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* A retained tile can belong to several backgrounds. Update the eviction
 * list only on transitions from zero owners or back to zero owners. */
typedef enum {
    CGX_GBA_UNCHANGED,
    CGX_GBA_FIRST_OWNER,
    CGX_GBA_SHARED,
    CGX_GBA_LAST_OWNER
} CgxGbaOwnership;

static inline CgxGbaOwnership cgxGbaShareTile(uint8_t* owners, unsigned bg, bool acquire) {
    if (!owners || bg >= 4) {
        return CGX_GBA_UNCHANGED;
    }
    const unsigned bit = 1u << bg;
    const unsigned old = *owners;
    if (((old & bit) != 0) == acquire) {
        return CGX_GBA_UNCHANGED;
    }
    *owners = (uint8_t)(old ^ bit);
    if (!old) {
        return CGX_GBA_FIRST_OWNER;
    }
    return *owners ? CGX_GBA_SHARED : CGX_GBA_LAST_OWNER;
}

typedef struct {
    unsigned first, end;
} CgxGbaSpan;

/* Cover every dirty tile with one or two half-open spans. With a budget of
 * two cache operations the largest gap saves the most bytes. The threshold
 * is the smallest profitable gap in tiles. Ignore padding bits at the end. */
static inline unsigned cgxGbaDirtySpans(const uint32_t* bits, unsigned tiles, unsigned minGap,
                                        CgxGbaSpan out[2]) {
    if (!bits || !tiles || tiles > 65536 || !out) {
        return 0;
    }
    unsigned first = tiles, last = 0, gap = 0, cut = 0;
    for (unsigned base = 0; base < tiles; base += 32) {
        uint32_t word = bits[base >> 5];
        if (tiles - base < 32) {
            word &= (1u << (tiles - base)) - 1u;
        }
        while (word) {
#if defined(__GNUC__) || defined(__clang__)
            const unsigned bit = (unsigned)__builtin_ctz(word);
#else
            unsigned bit = 0;
            while (!(word & (1u << bit))) {
                ++bit;
            }
#endif
            const unsigned tile = base + bit;
            if (first == tiles) {
                first = tile;
            } else if (tile - last - 1 > gap) {
                gap = tile - last - 1;
                cut = tile;
            }
            last = tile;
            word &= word - 1;
        }
    }
    if (first == tiles) {
        return 0;
    }
    out[0].first = first;
    out[0].end = last + 1;
    if (!gap || gap < minGap) {
        return 1;
    }
    out[1].first = cut;
    out[1].end = out[0].end;
    out[0].end = cut - gap;
    return 2;
}

/* Use the same winding for each four-vertex tile, ordered TL, TR, BR, BL. */
static inline bool cgxGbaQuadIndices(uint16_t* dst, size_t capacity, unsigned quads) {
    if (quads > 16384 || quads > capacity / 6 || (quads && !dst)) {
        return false;
    }
    for (unsigned q = 0; q < quads; ++q) {
        const uint16_t v = (uint16_t)(q * 4);
        *dst++ = v;
        *dst++ = v + 1;
        *dst++ = v + 2;
        *dst++ = v;
        *dst++ = v + 2;
        *dst++ = v + 3;
    }
    return true;
}

/* Reserve setup, clear, presentation and finalization separately. Include
 * both the depth and color draws when counting ordinary object batches. */
enum { CGX_GBA_WORDS_PER_DRAW = 64 };
static inline bool cgxGbaDrawsFit(size_t available, size_t reserved, size_t draws) {
    return reserved <= available && draws <= (available - reserved) / CGX_GBA_WORDS_PER_DRAW;
}

/* A producer can retry smaller strips before it emits any GPU work. Keep
 * the same coordinate system in all strips. Pass NULL for uniform display.
 * Never merge two sides of a forced blank transition. */
static inline CgxGbaSpan cgxGbaNextStrip(const uint16_t* display, unsigned height, unsigned first,
                                         unsigned limit) {
    CgxGbaSpan result = {first, first};
    if (first >= height || !limit) {
        return result;
    }
    result.end = first + (limit < height - first ? limit : height - first);
    if (display) {
        for (unsigned y = first + 1; y < result.end; ++y) {
            if ((display[y] ^ display[first]) & 0x80u) {
                result.end = y;
                break;
            }
        }
    }
    return result;
}

static inline bool cgxGbaReduceStrip(CgxGbaSpan* strip) {
    if (!strip || strip->first >= strip->end || strip->end - strip->first == 1) {
        return false;
    }
    strip->end -= (strip->end - strip->first) / 2;
    return true;
}
#endif
