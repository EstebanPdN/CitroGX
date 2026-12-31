#ifndef CITROGX_CANVAS_H
#define CITROGX_CANVAS_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum { CGX_RGBA8, CGX_RGBA5551, CGX_RGB565 } CgxFormat;
typedef struct {
    void* data;
    void* depth;
    unsigned width, height, size;
    CgxFormat format;
    bool vram;
} CgxImage;

typedef struct {
    float x, y, z;
    int16_t u, v; /* Normalized texture coordinates in units of 1/4096. */
} CgxVertex;

typedef struct {
    float x, y, w, h;
} CgxRect;

/* The canvas owns the GX queue. Initialize gfx with RGB565 on both LCDs first.
 * Do not use the scene renderer or another GX queue concurrently. */
bool cgxCanvasInit(unsigned commandBytes);
void cgxCanvasWait(void);
void cgxCanvasExit(void);
bool cgxCanvasBegin(bool sync);
bool cgxCanvasEnd(void);
unsigned cgxCanvasWordsLeft(void);

/* Images use tiled storage. A depth attachment adds D24S8 and requires VRAM.
 * Wait for GPU completion before destroying or rewriting an in-flight image. */
bool cgxImageInit(CgxImage* image, unsigned width, unsigned height, CgxFormat format, bool vram,
                  bool depth);
void cgxImageFree(CgxImage* image);
/* Queue transfers of cache-clean linear memory. Upload from RGBA8. Rows are a multiple of eight.
 * A picture below 64 x 64 pixels is tiled by the CPU during the call, because the transfer unit of
 * the console can stop on it. Read back the entire image in its own format, invalidate after
 * completion. A readback needs an image of 64 x 64 pixels or more. */
bool cgxCanvasUpload(const CgxImage* image, const void* pixels, unsigned pitch, unsigned rows);
bool cgxCanvasReadback(const CgxImage* image, void* pixels);

/* LCD targets are 240x400 or 240x320. Rotate their logical coordinates.
 * Clear with a packed pixel (repeat it in both halves for 16-bit images). */
bool cgxCanvasTarget(const CgxImage* image, bool rotated, bool clear, uint32_t color);
bool cgxCanvasPresent(const CgxImage* image, bool top);
/* Top-left pixel coordinates. Use NULL for a solid rectangle in 0xAABBGGRR.
 * With a texture, color is ignored. Set abgr for reversed RGBA8 channels. */
bool cgxCanvasQuad(const CgxImage* image, CgxRect src, CgxRect dst, bool linear, bool abgr,
                   uint32_t color);

/* Low-level indexed triangles. Draw with GPU enums from libctru.
 * All vertices and indices must be cache-clean in linear memory.
 * Supply offsets in clip space and a half-open scissor in target coordinates. */
typedef struct {
    unsigned left, bottom, right, top;
    float x, y;
    bool alphaTest; /* Discard transparent texels. */
    unsigned depthFunc, writeMask;
    bool stencil;
    unsigned stencilFunc, reference, compareMask, writeStencil, passOp;
    bool mix; /* Interpolate RGB from the texture towards the constant by its alpha. */
    uint32_t constant;
    bool blend; /* Use constant RGB and constant alpha as source and destination factors. */
    uint32_t factors;
    /* Subtract RGB before blending to bias a normalized target towards truncation.
     * This uses the same combiner as mix. Only one of the two can be enabled. */
    uint32_t subtract;
} CgxPaint;

bool cgxCanvasViewport(unsigned x, unsigned y, unsigned width, unsigned height);
bool cgxCanvasBind(const CgxImage* image, const CgxVertex* vertices);
bool cgxCanvasTriangles(const CgxPaint* paint, const uint16_t* indices, unsigned count);

#ifdef __cplusplus
}
#endif
#endif
