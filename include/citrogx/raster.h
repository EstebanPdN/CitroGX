// Packed triangle lists, offscreen passes and independent RGB565 LCDs.
#ifndef CITROGX_RASTER_H
#define CITROGX_RASTER_H

#include <3ds.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    void* data;
    unsigned width, height, size;
    GPU_TEXCOLOR format;
    bool vram;
} CgxTexture;

// Integer pixels from the top left. Set w to 1 and z to 0..32767.
// UVs use units of 1/4096, with v=4096 at the top. Supply RGBA bytes.
typedef struct {
    int16_t x, y, z, w, u, v;
    uint8_t r, g, b, a;
} CgxRasterVertex;

// Five consecutive PICA registers per texture combiner.
typedef struct {
    uint32_t source, operand, combiner, color, scale;
} CgxStage;
typedef struct {
    CgxStage stage[6];
    uint32_t update, alpha, stencil, stencilOp, depth, blend;
} CgxMaterial;

// Own GX exclusively between init and shutdown. Initialize gfx first.
// Use one thread. Do not run the scene renderer at the same time.
bool cgxInit(void);
void cgxShutdown(void);
// Begin waits for the last submission. End queues the frame and returns.
// Pair every successful begin with end, including after a recording error.
// A failed frame is discarded. Wait outside recording before reusing GPU
// inputs. A negative timeout waits indefinitely. A timeout retains ownership.
bool cgxBegin(void);
bool cgxEnd(void);
bool cgxWait(int64_t timeoutNs);

// Initialize an empty texture. Use powers of two from 8 to 1024 and one
// of GPU_RGBA8, GPU_RGBA5551 or GPU_RGB565. Free after the last wait.
bool cgxTextureInit(CgxTexture* texture, unsigned width, unsigned height, GPU_TEXCOLOR format,
                    bool vram);
void cgxTextureFree(CgxTexture* texture);
// Supply valid, cache-clean GX buffers, dimensions and flags as for
// GX_DisplayTransfer. Outside a frame this call waits for completion.
// The destination needs 64 x 64 pixels or more. A smaller transfer can stop
// the GPU of a console, so this call rejects it.
bool cgxTransfer(const void* source, uint32_t sourceDim, void* destination, uint32_t destinationDim,
                 uint32_t flags);

// Use a VRAM texture and an optional 128-byte aligned VRAM depth buffer
// of width * height * 4 bytes (full texture size). Clear sets both to zero.
// The viewport starts at the top left of the texture.
bool cgxTarget(const CgxTexture* color, void* depth24Stencil8, unsigned width, unsigned height,
               bool clear);
// Select a double-buffered RGB565 LCD. Only selected screens swap.
// Use rect and blit for logical screen coordinates. Raw triangles use
// the physical target coordinates (240 x 400 or 240 x 320).
bool cgxScreen(gfxScreen_t screen, bool clear);

// Default material passes primary color through and writes color only.
CgxMaterial cgxMaterial(void);
// Supply cache-clean vertices in linear memory. Count must be a multiple
// of three. Both optional texture units use the same UV coordinates.
bool cgxDraw(const CgxMaterial* material, const CgxTexture* tex0, const CgxTexture* tex1,
             const CgxRasterVertex* vertices, unsigned count);
// Adjacent rectangles or blits with the same texture and mode share a draw.
// Solid color is 0xAABBGGRR with source alpha blending. Blits are opaque.
// For 0xAARRGGBB pixels uploaded as GPU_RGBA8, set argb to true.
// Source and destination rectangles use pixel coordinates from the top left.
bool cgxRect(int x, int y, int w, int h, uint32_t rgba);
bool cgxBlit(const CgxTexture* texture, bool argb, int x, int y, int w, int h, float sx, float sy,
             float sw, float sh);
// Multiply native texture RGB by vertex color 0xFFBBGGRR. Ignore the high byte.
// White preserves the texture. A color change alone does not split a batch.
bool cgxBlitTint(const CgxTexture* texture, int x, int y, int w, int h, float sx, float sy,
                 float sw, float sh, uint32_t rgb);

#ifdef __cplusplus
}
#endif
#endif
