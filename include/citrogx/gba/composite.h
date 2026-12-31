#ifndef CITROGX_GBA_COMPOSITE_H
#define CITROGX_GBA_COMPOSITE_H

#include <citrogx/canvas.h>
#include <citrogx/gba/tiles.h>
#include <limits.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Paints for a D24S8 canvas. Prepare geometry and the half-open clip rectangle
 * separately. The window pass and the second-target pass own different bits. */
enum {
    CGX_GBA_WINDOW_BIT = 4,
    CGX_GBA_SECOND_BIT = 8,
    CGX_GBA_WINDOW_OUTSIDE = 0,
    CGX_GBA_WINDOW_INSIDE = 1,
    CGX_GBA_WINDOW_ANY = 2
};

enum { CGX_GBA_FX_NONE = 0, CGX_GBA_FX_ALPHA = 1, CGX_GBA_FX_BRIGHTEN = 2, CGX_GBA_FX_DARKEN = 3 };

typedef struct {
    unsigned effect;
    unsigned eva, evb, evy; /* Coefficients in sixteenths. */
    bool secondTarget;      /* Is the new pixel eligible for the next blend? */
    bool complement;        /* Draw only over an ineligible destination. */
    bool customFactors;     /* Use factors instead of expanding eva and evb. */
    uint32_t factors;       /* Low three bytes multiply source RGB, high byte multiplies destination. */
    uint32_t subtract;      /* Optional per-channel bias before alpha blending, 0x00BBGGRR. */
} CgxGbaBlend;

/* Integer palette math for offline conversion and pixel comparison. Use
 * BGR555 inputs and output. A normalized GPU blend can round differently. */
static inline uint16_t cgxGbaMix555(uint16_t front, uint16_t back, unsigned effect, unsigned eva,
                                    unsigned evb, unsigned evy) {
    const unsigned a = eva > 16 ? 16 : eva;
    const unsigned b = evb > 16 ? 16 : evb;
    const unsigned y = evy > 16 ? 16 : evy;
    unsigned result = 0;
    for (unsigned shift = 0; shift < 15; shift += 5) {
        unsigned v = (front >> shift) & 31u;
        if (effect == CGX_GBA_FX_ALPHA) {
            v = (v * a + ((back >> shift) & 31u) * b) / 16;
        } else if (effect == CGX_GBA_FX_BRIGHTEN) {
            v += (31 - v) * y / 16;
        } else if (effect == CGX_GBA_FX_DARKEN) {
            v -= v * y / 16;
        }
        result |= (v > 31 ? 31 : v) << shift;
    }
    return (uint16_t)result;
}

/* Native register encodings used by CgxPaint. No platform headers are required. */
enum {
    CGX_GBA_ALWAYS = 1,
    CGX_GBA_EQUAL = 2,
    CGX_GBA_GREATER = 6,
    CGX_GBA_KEEP = 0,
    CGX_GBA_REPLACE = 2,
    CGX_GBA_INVERT = 5,
    CGX_GBA_WRITE_RGBA = 15,
    CGX_GBA_WRITE_DEPTH = 16
};

static inline uint32_t cgxGbaClearColor(uint16_t bgr555) {
    const uint32_t pixel = cgxGbaRgba5551(bgr555, true);
    return pixel | (pixel << 16);
}

static inline unsigned cgxGbaWeight(unsigned sixteenths) {
    return sixteenths >= 16 ? 255 : (255 * sixteenths) / 16;
}

static inline uint32_t cgxGbaFactors(unsigned eva, unsigned evb) {
    const uint32_t source = cgxGbaWeight(eva);
    return source | (source << 8) | (source << 16) | ((uint32_t)cgxGbaWeight(evb) << 24);
}

/* Smaller keys come first in front-to-back order. Layer 0..3 means BG0..3,
 * 4 means OBJ. An object wins a tie with a background. All other layers sort last. */
static inline unsigned cgxGbaLayerKey(unsigned priority, unsigned layer) {
    if (priority > 3 || layer > 4) {
        return 20;
    }
    return 5 * priority + (layer == 4 ? 0 : layer + 1);
}

/* A depth clear of zero rejects invalid indices. The first OAM entry is nearest.
 * Use identical vertex depths for the priority pass and the subsequent color pass. */
static inline float cgxGbaObjDepth(unsigned oamIndex) {
    return oamIndex < 128 ? ((float)oamIndex - 128.0f) * (1.0f / 129.0f) : 0.0f;
}

/* Clip rows to a viewport before transforming them to target coordinates.
 * Set flipY for a top-down source and a bottom-left target. On an empty or
 * overflowing interval leave the paint unchanged and skip the draw. */
static inline bool cgxGbaBand(CgxPaint* paint, unsigned left, unsigned right, unsigned firstLine,
                              unsigned lines, unsigned viewHeight, unsigned yOffset, bool flipY) {
    if (!paint || left >= right || !lines || firstLine >= viewHeight ||
        yOffset > UINT_MAX - viewHeight) {
        return false;
    }
    const unsigned available = viewHeight - firstLine;
    const unsigned count = lines < available ? lines : available;
    paint->left = left;
    paint->right = right;
    paint->bottom = yOffset + (flipY ? available - count : firstLine);
    paint->top = paint->bottom + count;
    return true;
}

static inline CgxPaint cgxGbaBasePaint(unsigned depth, unsigned writes, bool discardZeroAlpha) {
#ifdef __cplusplus
    CgxPaint p{};
#else
    CgxPaint p = {0};
#endif
    p.depthFunc = depth;
    p.writeMask = writes;
    p.alphaTest = discardZeroAlpha;
    return p;
}

/* Clear the full stencil plane with a covering rectangle. Texture alpha is ignored.
 * For partial ownership, narrow writeStencil before issuing the triangles. */
static inline CgxPaint cgxGbaStencilClear(void) {
    CgxPaint p = cgxGbaBasePaint(CGX_GBA_ALWAYS, 0, false);
    p.stencil = true;
    p.stencilFunc = CGX_GBA_ALWAYS;
    p.passOp = CGX_GBA_REPLACE;
    p.compareMask = p.writeStencil = 255;
    return p;
}

static inline CgxPaint cgxGbaObjWindow(void) {
    CgxPaint p = cgxGbaStencilClear();
    p.alphaTest = true;
    p.reference = p.writeStencil = CGX_GBA_WINDOW_BIT;
    return p;
}

static inline CgxPaint cgxGbaBackdrop(bool secondTarget, bool stencil) {
    CgxPaint p = cgxGbaBasePaint(CGX_GBA_ALWAYS, 0, false);
    if (stencil) {
        p.stencil = true;
        p.stencilFunc = CGX_GBA_ALWAYS;
        p.writeStencil = CGX_GBA_SECOND_BIT;
        p.reference = secondTarget ? CGX_GBA_SECOND_BIT : 0;
        p.passOp = CGX_GBA_REPLACE;
    }
    return p;
}

static inline void cgxGbaGateWindow(CgxPaint* paint, unsigned region) {
    if (region == CGX_GBA_WINDOW_INSIDE || region == CGX_GBA_WINDOW_OUTSIDE) {
        paint->stencil = true;
        paint->stencilFunc = CGX_GBA_EQUAL;
        paint->compareMask |= CGX_GBA_WINDOW_BIT;
        if (region == CGX_GBA_WINDOW_INSIDE) {
            paint->reference |= CGX_GBA_WINDOW_BIT;
        }
    }
}

static inline CgxPaint cgxGbaObjPriority(unsigned region, bool stencil) {
    CgxPaint p = cgxGbaBasePaint(CGX_GBA_GREATER, CGX_GBA_WRITE_DEPTH, true);
    if (stencil) {
        cgxGbaGateWindow(&p, region);
    }
    return p;
}

/* For two coincident draws, test the final state first. Only the last draw can
 * change the bit, so a pixel can never pass both tests. Pass numbers are 0 and 1. */
static inline bool cgxGbaAlphaPass(bool secondTarget, unsigned pass) {
    return pass == (secondTarget ? 0u : 1u);
}

/* Translate one visible BG (0..3) or OBJ (4) into zero, one or two paints.
 * window is the six-bit mask for the band. Set semiTransparent only for OBJ.
 * Submit both branches with stencil enabled, in the returned order. */
static inline unsigned cgxGbaPlanLayer(CgxGbaBlend out[2], unsigned layer, uint8_t window,
                                       bool semiTransparent, uint16_t control, uint16_t weights,
                                       uint16_t brightness) {
    if (!out || layer > 4 || !(window & (1u << layer))) {
        return 0;
    }
#ifdef __cplusplus
    CgxGbaBlend fx{};
#else
    CgxGbaBlend fx = {0};
#endif
    const bool first = (control & (1u << layer)) != 0;
    const bool special = (window & 0x20u) != 0;
    const bool force = layer == 4 && semiTransparent;
    const unsigned effect = (control >> 6) & 3u;
    const bool bright = special && first && effect >= CGX_GBA_FX_BRIGHTEN;
    fx.secondTarget = (control & (0x100u << layer)) != 0;
    if (special && (control & 0x3f00u) && (force || (first && effect == CGX_GBA_FX_ALPHA))) {
        fx.effect = CGX_GBA_FX_ALPHA;
        fx.eva = weights & 31u;
        fx.evb = (weights >> 8) & 31u;
        const unsigned index = fx.secondTarget ? 0 : 1;
        out[index] = fx;
        fx.complement = true;
        /* A semi-transparent OBJ keeps its brightness effect where it covers no second target. */
        fx.effect = bright ? effect : (unsigned)CGX_GBA_FX_NONE;
        fx.evy = bright ? brightness & 31u : 0;
        out[1 - index] = fx;
        return 2;
    }
    if (bright) {
        fx.effect = effect;
        fx.evy = brightness & 31u;
    }
    out[0] = fx;
    return 1;
}

/* Use a null blend for ordinary opaque pixels. When compositing with stencil,
 * draw the alpha branch over eligible pixels and its complement over the rest.
 * A complement may use a brightness effect instead of an opaque copy. */
static inline CgxPaint cgxGbaColorPaint(bool object, unsigned region, bool stencil,
                                        const CgxGbaBlend* blend) {
    const bool second = blend && blend->secondTarget;
    const bool complement = blend && blend->complement;
    const bool alpha = blend && !complement && blend->effect == CGX_GBA_FX_ALPHA;
    CgxPaint p = cgxGbaBasePaint(object ? CGX_GBA_EQUAL : CGX_GBA_ALWAYS, CGX_GBA_WRITE_RGBA, true);
    if (alpha) {
        p.blend = true;
        p.factors = blend->customFactors ? blend->factors : cgxGbaFactors(blend->eva, blend->evb);
        p.subtract = blend->subtract & 0xffffffu;
    } else if (blend && (blend->effect == CGX_GBA_FX_BRIGHTEN || blend->effect == CGX_GBA_FX_DARKEN)) {
        p.mix = true;
        p.constant = (uint32_t)cgxGbaWeight(blend->evy) << 24;
        if (blend->effect == CGX_GBA_FX_BRIGHTEN) {
            p.constant |= 0xffffffu;
        }
    }
    if (stencil) {
        p.stencil = true;
        p.writeStencil = CGX_GBA_SECOND_BIT;
        if (alpha || complement) {
            /* PICA shares one reference for compare and replace. When the
             * previous bit is known, toggle it only if the new state differs. */
            p.stencilFunc = CGX_GBA_EQUAL;
            p.compareMask = CGX_GBA_SECOND_BIT;
            p.reference = alpha ? CGX_GBA_SECOND_BIT : 0;
            p.passOp = alpha != second ? CGX_GBA_INVERT : CGX_GBA_KEEP;
        } else {
            p.stencilFunc = CGX_GBA_ALWAYS;
            p.reference = second ? CGX_GBA_SECOND_BIT : 0;
            p.passOp = CGX_GBA_REPLACE;
        }
        cgxGbaGateWindow(&p, region);
    }
    return p;
}

#ifdef __cplusplus
}
#endif

#endif /* CITROGX_GBA_COMPOSITE_H */
