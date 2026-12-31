#ifndef CITROGX_DS_VIDEO_HPP
#define CITROGX_DS_VIDEO_HPP

#ifndef __3DS__
#error "CitroGX DS video requires the libctru target"
#endif
#include <3ds.h>

// One render thread owns the device. GSP's completion callback publishes
// LCD swaps only after the last transfer of the image.
namespace citrogx::ds::video {
// One owner per process. Do not bind another graphics queue or use the
// high-level Painter while this device is live. Initialize gfx first.
// Both callbacks run on the submitting thread and must not reenter video.
struct Hooks {
    int (*stalled)() = nullptr;
    void (*observe)(const u32* list, u32 bytes) = nullptr;
};
struct Sampler {
    void* data = nullptr;
    u16 width = 0, height = 0;
    GPU_TEXCOLOR fmt = GPU_RGBA8;
    bool vram = false;
    u32 border = 0, param = 0;
};
struct FrameBuf {
    void* colorBuf = nullptr;
    void* depthBuf = nullptr;
    GPU_COLORBUF colorFmt = GPU_RB_RGBA8;
    GPU_DEPTHBUF depthFmt = GPU_RB_DEPTH24_STENCIL8;
    unsigned width = 0, height = 0;
};
struct Target {
    FrameBuf frameBuf{};
    gfxScreen_t screen = GFX_TOP;
    gfx3dSide_t side = GFX_LEFT;
    u32 transferFlags = 0;
    bool linked = false, used = false, ownsColor = false;
};

// Allocate the linear command arena once. Pass its size in bytes, a
// multiple of 16. Pair a successful start() with fini() after destroying
// all targets and releasing all samplers.
bool start(u32 bytes, Hooks callbacks = {}) noexcept;
void fini() noexcept;
// Borrow the primary queue for manual second-eye / interleaved lists.
// Do not change its storage, capacity, or completion callback.
gxCmdQueue_s* queue() noexcept;
// begin() drains the previous image. Set sync to wait for the next
// VBlank as well. Queue clears and draws in order, set the output links,
// and mark each drawn target used. end() submits transfers asynchronously.
// split() queues the current list before an ordered clear or target change.
bool begin(bool sync) noexcept;
// Record a second image in caller-owned linear storage while the primary
// queue runs. Supply an empty queue and a 16-byte aligned buffer. endRecord
// restores the primary queue. The caller owns replay, ordering and fences.
bool beginRecord(gxCmdQueue_s* alternate, u32* buffer, unsigned words) noexcept;
void endRecord() noexcept;
bool end() noexcept;
bool split() noexcept;
// Close the current GPUCMD list, including an externally bound overlap list.
// Returns false for an empty list or insufficient finalization space.
bool splitFrame(u32** buffer, u32* words) noexcept;
float drawingTime() noexcept;

// Clear depth to zero. Supply the color in the target format.
// Clear a whole target or a range of complete tile rows, counted from
// the top. The device fills the matching physical rows in reverse order.
bool clearRows(Target*, u32 colour, unsigned first, unsigned count) noexcept;
bool clear(Target*, u32 colour) noexcept;
bool transfer(const FrameBuf*, gfxScreen_t, gfx3dSide_t, u32 flags) noexcept;
// Rejects a destination below 64 x 64 pixels, because such a transfer can stop the GPU of a console.
bool syncTransfer(u32* src, u32 srcDim, u32* dst, u32 dstDim, u32 flags) noexcept;
// A null target detaches the current link. The two top links share one swap.
// A used right target requires a used left target in the same frame.
void output(Target*, gfxScreen_t, gfx3dSide_t, u32 flags) noexcept;
void destroy(Target*) noexcept;
// Physical dimensions, before LCD rotation. RGB8, 240 x 400 or 240 x 320.
Target* lcd(unsigned width, unsigned height) noexcept;
// Surface borrows the sampler's pixels and owns any depth buffer.
Target* surface(Sampler*, bool depth) noexcept;
// Use RGBA8 or A4. Both dimensions must be powers of two in [8, 1024].
// Release CPU-written data only after the next successful begin().
bool texture(Sampler*, unsigned width, unsigned height, GPU_TEXCOLOR, bool vram = false) noexcept;
void release(Sampler*) noexcept;
inline void filter(Sampler* sampler, GPU_TEXTURE_FILTER_PARAM mag,
                   GPU_TEXTURE_FILTER_PARAM min) noexcept {
    constexpr u32 mask = GPU_TEXTURE_MAG_FILTER(1) | GPU_TEXTURE_MIN_FILTER(1);
    sampler->param =
        (sampler->param & ~mask) | GPU_TEXTURE_MAG_FILTER(mag) | GPU_TEXTURE_MIN_FILTER(min);
}
inline void wrap(Sampler* sampler, GPU_TEXTURE_WRAP_PARAM s, GPU_TEXTURE_WRAP_PARAM t) noexcept {
    constexpr u32 mask = GPU_TEXTURE_WRAP_S(3) | GPU_TEXTURE_WRAP_T(3);
    sampler->param = (sampler->param & ~mask) | GPU_TEXTURE_WRAP_S(s) | GPU_TEXTURE_WRAP_T(t);
}
} // namespace citrogx::ds::video

#endif
