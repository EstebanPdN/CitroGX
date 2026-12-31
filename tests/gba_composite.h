#ifndef CITROGX_TEST_GBA_COMPOSITE_H
#define CITROGX_TEST_GBA_COMPOSITE_H

#include <citrogx/gba/composite.h>
#include <stddef.h>

/* Return the first failing line to the host runner or the on-device display. */
#define CGX_CHECK_PAINT(expr)                                                                          \
    do {                                                                                               \
        if (!(expr)) {                                                                                 \
            return __LINE__;                                                                           \
        }                                                                                              \
    } while (0)

static unsigned checkGbaComposite(void) {
    CGX_CHECK_PAINT(cgxGbaClearColor(0) == 0x00010001u);
    CGX_CHECK_PAINT(cgxGbaClearColor(31) == 0xf801f801u);
    CGX_CHECK_PAINT(cgxGbaClearColor(0x7fe0) == 0x07ff07ffu);
    CGX_CHECK_PAINT(cgxGbaWeight(0) == 0 && cgxGbaWeight(1) == 15 && cgxGbaWeight(8) == 127);
    CGX_CHECK_PAINT(cgxGbaWeight(16) == 255 && cgxGbaWeight(UINT_MAX) == 255);
    CGX_CHECK_PAINT(cgxGbaFactors(5, 11) == 0xaf4f4f4fu);
    CGX_CHECK_PAINT(cgxGbaFactors(31, 0) == 0x00ffffffu);

    CGX_CHECK_PAINT(cgxGbaLayerKey(1, 4) == 5 && cgxGbaLayerKey(1, 0) == 6);
    CGX_CHECK_PAINT(cgxGbaLayerKey(0, 3) < cgxGbaLayerKey(1, 4));
    CGX_CHECK_PAINT(cgxGbaLayerKey(3, 3) == 19 && cgxGbaLayerKey(3, 5) == 20);
    CGX_CHECK_PAINT(cgxGbaObjDepth(0) > -1.0f && cgxGbaObjDepth(127) < 0.0f);
    for (unsigned i = 1; i <= 128; ++i) {
        CGX_CHECK_PAINT(cgxGbaObjDepth(i - 1) < cgxGbaObjDepth(i));
    }
    CGX_CHECK_PAINT(cgxGbaObjDepth(128) == 0.0f);

    CgxGbaBlend pair[2];
    CGX_CHECK_PAINT(!cgxGbaPlanLayer(pair, 2, 3, false, 0, 0, 0));
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 3, 63, false, 0x3648, 0x0e04, 0) == 2);
    CGX_CHECK_PAINT(pair[0].complement && !pair[1].complement && pair[1].effect == 1);
    CGX_CHECK_PAINT(pair[1].eva == 4 && pair[1].evb == 14 && !pair[1].secondTarget);
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 4, 63, true, 0x1000, 0, 0) == 2);
    CGX_CHECK_PAINT(pair[0].secondTarget && !pair[0].complement && pair[1].complement);
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 1, 2, false, 0x82, 0, 16) == 1 && !pair[0].effect);
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 1, 34, false, 0x82, 0, 16) == 1);
    CGX_CHECK_PAINT(pair[0].effect == 2 && pair[0].evy == 16);
    /* A fade also reaches a semi-transparent OBJ, except where it blends with a second target. */
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 4, 63, true, 0x00ff, 0x1010, 16) == 1);
    CGX_CHECK_PAINT(pair[0].effect == 3 && pair[0].evy == 16 && !pair[0].complement);
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 4, 63, true, 0x20df, 0x0c04, 12) == 2);
    CGX_CHECK_PAINT(pair[0].effect == 3 && pair[0].complement && pair[0].evy == 12);
    CGX_CHECK_PAINT(pair[1].effect == 1 && !pair[1].complement && pair[1].eva == 4);
    CGX_CHECK_PAINT(cgxGbaPlanLayer(pair, 4, 31, true, 0x20df, 0x0c04, 12) == 1 && !pair[0].effect);
    CgxPaint p = cgxGbaStencilClear();
    CGX_CHECK_PAINT(p.stencil && p.stencilFunc == 1 && !p.alphaTest && p.writeMask == 0);
    CGX_CHECK_PAINT(p.writeStencil == 255 && p.reference == 0 && p.passOp == 2);
    p = cgxGbaObjWindow();
    CGX_CHECK_PAINT(p.alphaTest && p.stencil && p.depthFunc == 1 && p.writeMask == 0);
    CGX_CHECK_PAINT(p.reference == 4 && p.writeStencil == 4 && p.passOp == 2);
    p = cgxGbaObjPriority(CGX_GBA_WINDOW_INSIDE, true);
    CGX_CHECK_PAINT(p.alphaTest && p.depthFunc == 6 && p.writeMask == 16);
    CGX_CHECK_PAINT(p.stencil && p.stencilFunc == 2 && p.reference == 4 && p.compareMask == 4);
    CGX_CHECK_PAINT(p.writeStencil == 0 && p.passOp == 0);
    p = cgxGbaObjPriority(CGX_GBA_WINDOW_OUTSIDE, true);
    CGX_CHECK_PAINT(p.reference == 0 && p.compareMask == 4);
    CGX_CHECK_PAINT(!cgxGbaObjPriority(CGX_GBA_WINDOW_ANY, true).stencil);
    CGX_CHECK_PAINT(!cgxGbaObjPriority(CGX_GBA_WINDOW_INSIDE, false).stencil);
    p = cgxGbaBackdrop(true, true);
    CGX_CHECK_PAINT(p.stencil && p.passOp == 2 && p.reference == 8 && p.writeStencil == 8);
    CGX_CHECK_PAINT(!p.alphaTest && !p.writeMask && p.depthFunc == 1);
    CGX_CHECK_PAINT(cgxGbaBackdrop(false, true).reference == 0);
    CGX_CHECK_PAINT(!cgxGbaBackdrop(true, false).stencil);

    p = cgxGbaColorPaint(false, CGX_GBA_WINDOW_ANY, true, NULL);
    CGX_CHECK_PAINT(p.alphaTest && !p.mix && !p.blend && p.depthFunc == 1 && p.writeMask == 15);
    CGX_CHECK_PAINT(p.stencilFunc == 1 && p.writeStencil == 8 && p.passOp == 2 && p.reference == 0);
    CgxGbaBlend b = {CGX_GBA_FX_ALPHA, 5, 11, 6, true, false, false, 0, 0};
    p = cgxGbaColorPaint(true, CGX_GBA_WINDOW_INSIDE, true, &b);
    CGX_CHECK_PAINT(p.depthFunc == 2 && p.alphaTest && p.writeMask == 15);
    CGX_CHECK_PAINT(p.blend && !p.mix && p.factors == 0xaf4f4f4fu);
    CGX_CHECK_PAINT(p.compareMask == 12 && p.reference == 12 && p.passOp == 0);
    b.customFactors = true;
    b.factors = 0xab102030u;
    b.subtract = 0xff010203u;
    p = cgxGbaColorPaint(false, CGX_GBA_WINDOW_OUTSIDE, false, &b);
    CGX_CHECK_PAINT(!p.stencil && p.blend && p.factors == 0xab102030u && p.subtract == 0x010203u);
    b.effect = CGX_GBA_FX_BRIGHTEN;
    p = cgxGbaColorPaint(false, CGX_GBA_WINDOW_INSIDE, true, &b);
    CGX_CHECK_PAINT(p.mix && !p.blend && !p.subtract && p.constant == 0x5fffffffu);
    CGX_CHECK_PAINT(p.compareMask == 4 && p.reference == 12 && p.passOp == 2 && p.writeStencil == 8);
    b.effect = CGX_GBA_FX_DARKEN;
    b.evy = 27;
    p = cgxGbaColorPaint(false, CGX_GBA_WINDOW_ANY, false, &b);
    CGX_CHECK_PAINT(p.mix && !p.blend && !p.subtract && p.constant == 0xff000000u);

    /* Model both draws in submission order. Test both initial states of each
     * stencil bit, both new target states and all three window choices. */
    b.effect = CGX_GBA_FX_ALPHA;
    for (unsigned region = 0; region < 3; ++region) {
        for (unsigned state = 0; state < 8; ++state) {
            const bool inside = (state & 1) != 0, eligible = (state & 2) != 0;
            b.secondTarget = (state & 4) != 0;
            unsigned bits = 0xa3u | ((state & 3) << 2);
            unsigned draws = 0;
            for (unsigned pass = 0; pass < 2; ++pass) {
                b.complement = !cgxGbaAlphaPass(b.secondTarget, pass);
                p = cgxGbaColorPaint(false, region, true, &b);
                CGX_CHECK_PAINT(p.stencil && p.stencilFunc == 2 && p.writeStencil == 8);
                CGX_CHECK_PAINT(p.blend != b.complement && (p.passOp == 0 || p.passOp == 5));
                if (((bits ^ p.reference) & p.compareMask) == 0) {
                    CGX_CHECK_PAINT(p.blend == eligible);
                    ++draws;
                    if (p.passOp == 5) {
                        bits ^= p.writeStencil;
                    }
                }
            }
            const bool visible = region == 2 || region == (unsigned)inside;
            CGX_CHECK_PAINT(draws == (unsigned)visible);
            const bool finalTarget = visible ? b.secondTarget : eligible;
            CGX_CHECK_PAINT(bits == (0xa3u | (inside ? 4u : 0u) | (finalTarget ? 8u : 0u)));
        }
    }

    p = cgxGbaObjWindow();
    CGX_CHECK_PAINT(cgxGbaBand(&p, 2, 38, 3, 11, 160, 96, true));
    CGX_CHECK_PAINT(p.left == 2 && p.right == 38 && p.bottom == 242 && p.top == 253);
    CGX_CHECK_PAINT(cgxGbaBand(&p, 7, 9, 158, UINT_MAX, 160, 96, true));
    CGX_CHECK_PAINT(p.bottom == 96 && p.top == 98 && p.reference == 4);
    CGX_CHECK_PAINT(cgxGbaBand(&p, 5, 10, 158, 12, 160, 0, false));
    CGX_CHECK_PAINT(!cgxGbaBand(&p, 0, 1, 160, 1, 160, 0, true));
    CGX_CHECK_PAINT(!cgxGbaBand(&p, 1, 1, 0, 5, 160, 0, true));
    CGX_CHECK_PAINT(!cgxGbaBand(&p, 0, 1, 0, 0, 160, 0, false));
    CGX_CHECK_PAINT(!cgxGbaBand(&p, 0, 1, 0, 1, 160, UINT_MAX, true));
    CGX_CHECK_PAINT(p.left == 5 && p.right == 10 && p.bottom == 158 && p.top == 160);
    return 0;
}

#undef CGX_CHECK_PAINT
#endif /* CITROGX_TEST_GBA_COMPOSITE_H */
