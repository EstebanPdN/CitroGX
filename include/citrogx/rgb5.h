// Combine two 5-bit color planes in one PICA200 draw.
#ifndef CITROGX_RGB5_H
#define CITROGX_RGB5_H

#include <citrogx/raster.h>

enum {
    CGX_RGB5_SUBTRACT = 1,
    CGX_RGB5_HALF = 2,
    CGX_RGB5_BLACK = 4,
    CGX_RGB5_BYPASS = 8
};

// Both sources use RGBA8 with each RGB component stored as 8*n+1.
// Alpha 255 on plane A enables arithmetic. Alpha 255 on B allows
// halving. Store 127 to clear either flag. BLACK sets A to black
// before the operation. BYPASS disables arithmetic. Otherwise add
// or subtract, optionally halve, then clamp. Use an RGBA5551 target.
//
// Use rounded=false for truncating targets. Test the output with a
// ramp before using rounded=true on a normalized, rounding backend.
// Keep these materials outside the draw loop.
static inline CgxStage cgxRgb5Expand(bool opaque) {
    // P = P * 7/255 + P maps values near 8*n to the normalized range.
    CgxStage stage = {GPU_TEVSOURCES(GPU_PREVIOUS, GPU_CONSTANT, GPU_PREVIOUS) |
                          ((uint32_t)(opaque ? GPU_CONSTANT : GPU_PREVIOUS) << 16),
                      0, GPU_MULTIPLY_ADD, 0xFF070707, 0};
    return stage;
}

static inline CgxMaterial cgxRgb5(unsigned flags, bool rounded) {
    const unsigned a = (flags & CGX_RGB5_BLACK) ? GPU_CONSTANT : GPU_TEXTURE0;
    const bool subtract = (flags & CGX_RGB5_SUBTRACT) != 0;
    const bool half = (flags & CGX_RGB5_HALF) != 0;
    const unsigned useAlpha = GPU_TEVOPERANDS(0, 0, GPU_TEVOP_RGB_SRC_ALPHA);
    const unsigned passAlpha = GPU_PREVIOUS << 16;
    CgxMaterial m = cgxMaterial();
    CgxStage* s = m.stage;

    // Keep the full result in the delayed combiner buffer. Decode B's
    // eligibility with clamp(2*(alpha - 127)) in parallel.
    s[0].source = GPU_TEVSOURCES(a, GPU_TEXTURE1, 0) |
                  (GPU_TEVSOURCES(GPU_TEXTURE1, GPU_CONSTANT, 0) << 16);
    s[0].combiner = (subtract ? GPU_SUBTRACT : GPU_ADD) | (GPU_SUBTRACT << 16);
    s[0].color = 0x7F010101;
    s[0].scale = GPU_TEVSCALE_2 << 16;
    m.update = 1u << 8;

    // Average before saturation for addition. For subtraction, halve
    // the difference after clamping negative values to zero.
    s[1].color = 0x80010101;
    s[1].source = passAlpha | (subtract ? GPU_TEVSOURCES(GPU_PREVIOUS, GPU_CONSTANT, 0)
                                        : GPU_TEVSOURCES(a, GPU_TEXTURE1, GPU_CONSTANT));
    s[1].operand = subtract ? GPU_TEVOPERANDS(0, GPU_TEVOP_RGB_SRC_ALPHA, 0) : useAlpha;
    s[1].combiner = subtract ? GPU_MODULATE : GPU_INTERPOLATE;
    s[2].source = passAlpha | GPU_PREVIOUS_BUFFER;
    if (half) {
        s[2].source = passAlpha | GPU_TEVSOURCES(GPU_PREVIOUS, GPU_PREVIOUS_BUFFER, GPU_PREVIOUS);
        s[2].operand = useAlpha;
        s[2].combiner = GPU_INTERPOLATE;
    }

    // A subtraction loses the original +1. On a rounding target, move
    // odd half sums below the midpoint instead. Decode A's flag here.
    const bool lower = rounded && half;
    s[3].source = GPU_TEVSOURCES(GPU_PREVIOUS, GPU_CONSTANT, 0) |
                  (GPU_TEVSOURCES(GPU_TEXTURE0, GPU_CONSTANT, 0) << 16);
    s[3].combiner = (lower ? GPU_SUBTRACT : GPU_ADD) | (GPU_SUBTRACT << 16);
    s[3].color = ((flags & CGX_RGB5_BYPASS) ? 0xFF000000u : 0x7F000000u) |
                 (lower ? 0x020202u : subtract ? 0x010101u : 0u);
    s[3].scale = GPU_TEVSCALE_2 << 16;
    s[4].source = passAlpha | GPU_TEVSOURCES(GPU_PREVIOUS, a, GPU_PREVIOUS);
    s[4].operand = useAlpha;
    s[4].combiner = GPU_INTERPOLATE;
    s[4].color = 0xFF010101;
    s[5].source = GPU_PREVIOUS | (GPU_CONSTANT << 16);
    if (rounded) {
        s[5] = cgxRgb5Expand(true);
    }
    return m;
}
#endif
