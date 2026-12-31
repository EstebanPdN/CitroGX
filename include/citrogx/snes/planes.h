// PICA200 state for ordered background, object and decoration passes.
#ifndef CITROGX_SNES_PLANES_H
#define CITROGX_SNES_PLANES_H

#include <citrogx/rgb5.h>
#include <citrogx/snes/rows.h>

typedef struct {
    CgxMaterial ui;
    CgxMaterial background;
    CgxMaterial object;
    CgxMaterial mark[2];        // Clear/set protection on a depth win.
    CgxMaterial markedObject;
    CgxMaterial decoration;
} CgxSnesPlanes;

// Clear depth and stencil to zero at the start of each plane. Draw the
// backdrop, then backgrounds and objects in OAM order. The first opaque
// object owns bit zero even if it loses to a background. Transparent
// samples fail the alpha test and claim nothing.
static inline CgxSnesPlanes cgxSnesPlanes(bool rounded) {
    CgxSnesPlanes p;
    CgxMaterial m = cgxMaterial();
    m.stage[0].source = GPU_TEXTURE0 | (GPU_TEXTURE0 << 16);
    m.stage[0].combiner = GPU_MODULATE | (GPU_MODULATE << 16);
    m.alpha = 1 | (GPU_GREATER << 4);
    p.ui = m;
    if (rounded) {
        p.ui.stage[5] = cgxRgb5Expand(false);
    }
    m.depth = 1 | (GPU_GREATER << 4) | (GPU_WRITE_ALL << 8);
    p.background = m;
    for (unsigned i = 0; i < 2; ++i) {
        p.mark[i] = m;
        p.mark[i].stencil = 1 | (GPU_ALWAYS << 4) | (2 << 8) | (i << 17) | (2 << 24);
        p.mark[i].stencilOp = GPU_STENCIL_REPLACE << 8;
    }
    p.decoration = m;
    p.decoration.depth = 0xf00;
    p.decoration.stencil = 1 | (GPU_EQUAL << 4) | (2 << 24);
    p.object = m;
    p.object.stencil = 1 | (GPU_NOTEQUAL << 4) | (1 << 8) | (1 << 16) | (1 << 24);
    p.object.stencilOp = (GPU_STENCIL_REPLACE << 4) | (GPU_STENCIL_REPLACE << 8);
    // Increment on depth failure turns 0/2 into 1/3 without losing bit one.
    // On depth success the visible object also protects its own pixel.
    p.markedObject = m;
    p.markedObject.stencil = 1 | (GPU_NOTEQUAL << 4) | (3 << 8) | (3 << 16) | (1 << 24);
    p.markedObject.stencilOp = (GPU_STENCIL_INCR << 4) | (GPU_STENCIL_REPLACE << 8);
    return p;
}

// Expand a rectangle into two packed triangles. UVs use units of 1/4096.
// Reserve six vertices. Depth zero is reserved for the cleared background.
static inline void cgxSnesQuad(CgxRasterVertex* dst, int16_t x0, int16_t y0, int16_t x1, int16_t y1,
                               int16_t u0, int16_t v0, int16_t u1, int16_t v1,
                               uint16_t priority, uint32_t rgba) {
    const int16_t z = priority >= 2 ? (int16_t)(priority >> 1) : 1;
    CgxRasterVertex a = {x0, y0, z, 1, u0, v0, (uint8_t)rgba, (uint8_t)(rgba >> 8),
                         (uint8_t)(rgba >> 16), (uint8_t)(rgba >> 24)};
    dst[0] = a;
    a.x = x1;
    a.u = u1;
    dst[1] = dst[4] = a;
    a.y = y1;
    a.v = v1;
    dst[5] = a;
    a.x = x0;
    a.u = u0;
    dst[2] = dst[3] = a;
}
#endif
