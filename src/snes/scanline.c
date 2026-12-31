#include <citrogx/snes/scanline.h>
#include <string.h>

// A window contributes at most two internal edges. Use a wider integer
// for right + 1 so that a window can end at INT16_MAX.
static void insertEdge(CgxSnesSpans* spans, int x) {
    if (x <= spans->edges[0] || x >= spans->edges[spans->count]) {
        return;
    }
    unsigned i = 1;
    while (spans->edges[i] < x) {
        ++i;
    }
    if (spans->edges[i] != x) {
        for (unsigned j = ++spans->count; j > i; --j) {
            spans->edges[j] = spans->edges[j - 1];
        }
        spans->edges[i] = (int16_t)x;
    }
}

static unsigned windowBits(const CgxSnesSpans* spans, CgxSnesWindow w) {
    unsigned bits = 0;
    if (w.enabled) {
        for (unsigned i = 0; i < spans->count; ++i) {
            int x = spans->edges[i];
            if ((x >= w.left && x <= w.right) != w.inverted) {
                bits |= 1u << i;
            }
        }
    }
    return bits;
}

CgxSnesSpans cgxSnesWindows(int16_t first, int16_t end, CgxSnesWindow a,
                            CgxSnesWindow b, CgxSnesWindowOp op) {
    CgxSnesSpans spans = {{first, end}, first < end, 0};
    if (!spans.count || (!a.enabled && !b.enabled)) {
        return spans;
    }
    if (a.enabled && a.left <= a.right) {
        insertEdge(&spans, a.left);
        insertEdge(&spans, a.right + 1);
    }
    if (b.enabled && b.left <= b.right) {
        insertEdge(&spans, b.left);
        insertEdge(&spans, b.right + 1);
    }
    unsigned left = windowBits(&spans, a), right = windowBits(&spans, b);
    if (!a.enabled || !b.enabled || op == CgxSnesWindowOr) {
        spans.mask = left | right;
    } else if (op == CgxSnesWindowAnd) {
        spans.mask = left & right;
    } else {
        unsigned inverse = op == CgxSnesWindowXnor ? (1u << spans.count) - 1 : 0;
        spans.mask = left ^ right ^ inverse;
    }
    return spans;
}

static int signed13(int value) {
    return (int)(((uint32_t)value & 8191u) ^ 4096u) - 4096;
}

// Retain the sign and the low ten bits of the scroll difference.
static int clipped(int scroll, int center) {
    int delta = signed13(scroll) - center;
    return (int)((uint32_t)delta & 1023u) - (delta < 0 ? 1024 : 0);
}

// The address generator truncates each product separately. Accumulate
// modulo 2^32 so negative coordinates and large transforms stay defined.
static uint32_t origin(int a, int b, int center, int dx, int dy, int line) {
    const uint32_t mask = ~63u;
    return ((uint32_t)a * dx & mask) + ((uint32_t)b * dy & mask) +
           ((uint32_t)b * line & mask) + (uint32_t)center * 256u;
}

static inline uint8_t sample(const CgxSnesMode7* p, const uint16_t* words, uint32_t u, uint32_t v) {
    uint32_t x = u >> 8, y = v >> 8;
    unsigned tile;
    if (p->borderWidth && (x >= p->borderWidth || y >= p->borderHeight)) {
        tile = p->borderTile;
    } else if (p->outside != CgxSnesOutsideWrap && (x | y) >= 1024u) {
        if (p->outside == CgxSnesOutsideTransparent) {
            return 0;
        }
        tile = p->fillTile;
    } else {
        tile = words[((y >> 3) & 127) * 128 + ((x >> 3) & 127)] & 255;
    }
    return (uint8_t)(words[tile * 64 + (y & 7) * 8 + (x & 7)] >> 8);
}

bool cgxSnesMode7Row(const CgxSnesMode7* p, const uint16_t* words, size_t wordCount,
                     uint16_t line, const CgxSnesSpans* spans, int16_t first,
                     uint8_t* output, size_t width) {
    if (!p || !words || wordCount < CgxSnesMode7Words || !output || !width ||
        width > (size_t)(INT16_MAX - first) || p->mosaic > 16 ||
        (unsigned)p->outside > CgxSnesOutsideFill || p->borderWidth > 1024 ||
        p->borderHeight > 1024 || (!p->borderWidth != !p->borderHeight)) {
        return false;
    }
    int end = first + (int)width;
    CgxSnesSpans full = {{first, (int16_t)end}, 1, 0};
    if (!spans) {
        spans = &full;
    }
    if (spans->count > 5 || (spans->mask >> spans->count) != 0) {
        return false;
    }
    for (unsigned i = 0; i < spans->count; ++i) {
        if (spans->edges[i] < first || spans->edges[i + 1] > end ||
            spans->edges[i] >= spans->edges[i + 1]) {
            return false;
        }
    }
    if (!spans->count || spans->mask || spans->edges[0] != first ||
        spans->edges[spans->count] != end) {
        memset(output, 0, width);
    }

    int cx = signed13(p->centerX), cy = signed13(p->centerY);
    int dx = clipped(p->scrollX, cx), dy = clipped(p->scrollY, cy);
    int block = p->mosaic > 1 ? p->mosaic : 1;
    int y = block == 1 ? line : line - line % block;
    if (p->flipY) {
        y = 255 - y;
    }
    uint32_t u0 = origin(p->a, p->b, cx, dx, dy, y);
    uint32_t v0 = origin(p->c, p->d, cy, dx, dy, y);
    uint32_t du = p->flipX ? -p->a : p->a;
    uint32_t dv = p->flipX ? -p->c : p->c;
    for (unsigned i = 0; i < spans->count; ++i) {
        if (spans->mask & (1u << i)) {
            continue;
        }
        int x = spans->edges[i], remaining = spans->edges[i + 1] - x;
        int source = p->flipX ? 255 - x : x;
        uint32_t u = u0 + (uint32_t)source * p->a;
        uint32_t v = v0 + (uint32_t)source * p->c;
        uint8_t* dest = output + (x - first);
        if (block == 1) {
            for (int j = 0; j < remaining; ++j) {
                dest[j] = sample(p, words, u, v);
                u += du;
                v += dv;
            }
            continue;
        }
        int phase = x % block;
        int run = phase < 0 ? -phase : block - phase;
        while (remaining > 0) {
            if (run > remaining) {
                run = remaining;
            }
            memset(dest, sample(p, words, u, v), (size_t)run);
            dest += run;
            remaining -= run;
            u += du * run;
            v += dv * run;
            run = block;
        }
    }
    return true;
}
