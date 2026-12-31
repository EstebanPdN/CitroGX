#include <citrogx/detail/queue.hpp>
#include <citrogx/detail/transfer.hpp>
#include <citrogx/ds/video.hpp>
#include <citrogx/commands.hpp>
#include <atomic>
#include <new>
#include <cstdlib>

namespace citrogx::ds::video {
namespace {
Hooks hooks{};
constexpr unsigned capacity = 32;
gxCmdEntry_s entries[capacity];
gxCmdQueue_s primary{};
gxCmdQueue_s* recording = nullptr;
Target* links[3]{}; // top left, top right, bottom
u32* commands = nullptr;
u32 commandWords = 0;
bool open = false, failed = false;

// libctru can report an idle queue before its completion callback runs.
// Publish the entry count together with the LCDs to swap. A completion
// from an earlier partial submission must not swap an unfinished image.
constexpr unsigned left = 1, right = 2, bottom = 4, swapping = 8;
std::atomic<unsigned> pending{0};
std::atomic<u32> elapsed{0};
u32 started = 0;
LightEvent refresh;

void onVBlank(void* screen) {
    if (!screen) {
        LightEvent_Signal(&refresh);
    }
}

void completed(gxCmdQueue_s* q) {
    unsigned ticket = pending.load(std::memory_order_acquire);
    if (!ticket || ticket == swapping ||
        __atomic_load_n(&q->lastEntry, __ATOMIC_ACQUIRE) < (ticket >> 8)) {
        return;
    }
    if (!pending.compare_exchange_strong(ticket, swapping, std::memory_order_acq_rel)) {
        return;
    }
    elapsed.store(u32(svcGetSystemTick()) - started, std::memory_order_relaxed);
    if (ticket & left) {
        gfxScreenSwapBuffers(GFX_TOP, (ticket & right) != 0);
    }
    if (ticket & bottom) {
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
    }
    pending.store(0, std::memory_order_release);
}

bool idle() {
    // A stall leaves allocations in place. GSP may still access them.
    if (failed || (hooks.stalled && hooks.stalled()) || !gxCmdQueueWait(&primary, -1)) {
        failed = true;
        return false;
    }
    if (pending.load(std::memory_order_acquire)) {
        completed(&primary);
        while (pending.load(std::memory_order_acquire) == swapping) {
            svcSleepThread(10000);
        }
        if (pending.load(std::memory_order_acquire)) {
            failed = true;
            return false;
        }
    }
    return true;
}

// A full libctru queue triggers svcBreak. Retire a prefix if a scene has
// unusually many clears. The auxiliary queue has its own capacity checks.
bool reserve(unsigned count) {
    if (failed) {
        return false;
    }
    if (primary.numEntries + count <= capacity) {
        return true;
    }
    gxCmdQueueRun(&primary);
    if (!idle()) {
        return false;
    }
    gxCmdQueueStop(&primary);
    gxCmdQueueClear(&primary);
    return true;
}

unsigned slot(gfxScreen_t screen, gfx3dSide_t side) {
    return screen == GFX_BOTTOM ? 2u : unsigned(side == GFX_RIGHT);
}

void unlink(Target* target) {
    if (target && target->linked) {
        links[slot(target->screen, target->side)] = nullptr;
        target->linked = false;
    }
}

bool powerOfTwo(unsigned x) {
    return x >= 8 && x <= 1024 && !(x & (x - 1));
}
} // namespace

gxCmdQueue_s* queue() noexcept {
    return &primary;
}

bool start(u32 bytes, Hooks callbacks) noexcept {
    if (commands || bytes < 64 || (bytes & 15) || !citrogx::detail::acquire(citrogx::detail::Owner::DS)) {
        return false;
    }
    commands = static_cast<u32*>(linearMemAlign(bytes, 128));
    if (!commands) {
        citrogx::detail::release(citrogx::detail::Owner::DS);
        return false;
    }
    hooks = callbacks;
    commandWords = bytes / 4;
    primary = {};
    primary.entries = entries;
    primary.maxEntries = capacity;
    gxCmdQueueSetCallback(&primary, completed, nullptr);
    pending.store(0);
    elapsed.store(0);
    failed = open = false;
    GX_BindQueue(&primary);
    // Both LCDs use the same frame clock.
    LightEvent_Init(&refresh, RESET_ONESHOT);
    gspSetEventCallback(GSPGPU_EVENT_VBlank0, onVBlank, nullptr, false);
    gspSetEventCallback(GSPGPU_EVENT_VBlank1, onVBlank, &primary, false);
    return true;
}

void fini() noexcept {
    if (!commands || recording || open || !idle()) {
        return;
    }
    gxCmdQueueStop(&primary);
    GX_BindQueue(nullptr);
    GPUCMD_SetBuffer(nullptr, 0, 0);
    gspSetEventCallback(GSPGPU_EVENT_VBlank0, nullptr, nullptr, false);
    gspSetEventCallback(GSPGPU_EVENT_VBlank1, nullptr, nullptr, false);
    for (auto& link : links) {
        link = nullptr;
    }
    linearFree(commands);
    commands = nullptr;
    commandWords = 0;
    hooks = {};
    open = false;
    citrogx::detail::release(citrogx::detail::Owner::DS);
}

bool begin(bool sync) noexcept {
    if (!commands || recording || open || !idle()) {
        return false;
    }
    gxCmdQueueStop(&primary);
    gxCmdQueueClear(&primary);
    if (sync) {
        LightEvent_Clear(&refresh);
        if (LightEvent_WaitTimeout(&refresh, 1000000000LL)) {
            return false;
        }
    }
    GX_BindQueue(&primary);
    GPUCMD_SetBuffer(commands, commandWords, 0);
    open = true;
    return true;
}

bool beginRecord(gxCmdQueue_s* alternate, u32* buffer, unsigned words) noexcept {
    if (!commands || open || failed || recording || !alternate || alternate == &primary ||
        !alternate->entries || !alternate->maxEntries || alternate->numEntries || !buffer ||
        words < 16 || (words & 3) || (reinterpret_cast<std::uintptr_t>(buffer) & 15)) {
        return false;
    }
    recording = alternate;
    GX_BindQueue(alternate);
    GPUCMD_SetBuffer(buffer, words, 0);
    return true;
}
void endRecord() noexcept {
    if (!recording) {
        return;
    }
    GPUCMD_SetBuffer(nullptr, 0, 0);
    GX_BindQueue(&primary);
    recording = nullptr;
}

bool splitFrame(u32** buffer, u32* words) noexcept {
    if (!gpuCmdBufOffset) {
        return false;
    }
    const u32 used = gpuCmdBufOffset;
    if (!buffer || !words || !gpuCmdBuf || used > gpuCmdBufSize) {
        failed = true;
        return false;
    }
    citrogx::Words tail(gpuCmdBuf + used, gpuCmdBuf + gpuCmdBufSize);
    if (!tail.finishDraws(used)) {
        failed = true;
        return false;
    }
    *buffer = gpuCmdBuf;
    *words = used + u32(tail.size());
    GPUCMD_SetBuffer(tail.at(), gpuCmdBufSize - *words, 0);
    if (hooks.observe) {
        hooks.observe(*buffer, *words * 4);
    }
    return true;
}

bool split() noexcept {
    if ((!open && !recording) || (open && !reserve(5)) ||
        (recording && recording->numEntries >= recording->maxEntries)) {
        return false; // list, next fill and three LCD transfers
    }
    if (!gpuCmdBufOffset) {
        return true;
    }
    u32* buffer = nullptr;
    u32 words = 0;
    if (!splitFrame(&buffer, &words)) {
        return false;
    }
    if (R_FAILED(GX_ProcessCommandList(buffer, words * 4, GX_CMDLIST_FLUSH))) {
        failed = true;
    }
    return !failed;
}

bool end() noexcept {
    if (!open) {
        return false;
    }
    if (links[1] && links[1]->used && (!links[0] || !links[0]->used)) {
        return false;
    }
    if (!split()) {
        return false;
    }
    open = false;
    GPUCMD_SetBuffer(nullptr, 0, 0);
    unsigned swaps = 0;
    for (unsigned i = 0; i < 3; ++i) {
        auto* target = links[i];
        if (!target || !target->used) {
            continue;
        }
        if (!transfer(&target->frameBuf, target->screen, target->side, target->transferFlags)) {
            failed = true;
            return false;
        }
        target->used = false;
        swaps |= 1u << i;
    }
    // Early submission may have completed all draws already. In that
    // case the queue still has to accept subsequent deferred LCD copies.
    started = u32(svcGetSystemTick());
    if (primary.numEntries) {
        pending.store((unsigned(primary.numEntries) << 8) | swaps, std::memory_order_release);
    } else {
        elapsed.store(0, std::memory_order_relaxed);
    }
    gxCmdQueueRun(&primary);
    if (!swaps) {
        completed(&primary);
    }
    return true;
}

float drawingTime() noexcept {
    return float(elapsed.load(std::memory_order_relaxed)) * (1000.f / float(SYSCLOCK_ARM11));
}

bool transfer(const FrameBuf* frame, gfxScreen_t screen, gfx3dSide_t side, u32 flags) noexcept {
    if (!commands || recording || failed || !frame || !frame->colorBuf ||
        primary.numEntries >= capacity) {
        return false;
    }
    if (frame->width != 240 || frame->height != (screen == GFX_TOP ? 400u : 320u) ||
        (screen == GFX_BOTTOM && side != GFX_LEFT)) {
        return false;
    }
    auto* dst = reinterpret_cast<u32*>(gfxGetFramebuffer(screen, side, nullptr, nullptr));
    const auto dim = GX_BUFFER_DIM(frame->width, frame->height);
    return dst &&
           R_SUCCEEDED(GX_DisplayTransfer(static_cast<u32*>(frame->colorBuf), dim, dst, dim, flags));
}

bool syncTransfer(u32* src, u32 srcDim, u32* dst, u32 dstDim, u32 flags) noexcept {
    if (!commands || recording || open || !src || !dst || !citrogx::detail::transfers(dstDim) || !idle()) {
        return false;
    }
    gxCmdQueueStop(&primary);
    gxCmdQueueClear(&primary);
    GX_BindQueue(&primary);
    if (R_FAILED(GX_DisplayTransfer(src, srcDim, dst, dstDim, flags))) {
        return false;
    }
    gxCmdQueueRun(&primary);
    return idle();
}

bool clear(Target* target, u32 colour) noexcept {
    return target && clearRows(target, colour, 0, target->frameBuf.height);
}

bool clearRows(Target* target, u32 colour, unsigned first, unsigned count) noexcept {
    if (!commands || !target || failed || (!open && !recording) ||
        (recording && recording->numEntries >= recording->maxEntries) || (open && !reserve(5))) {
        return false;
    }
    const auto& fb = target->frameBuf;
    if (!fb.colorBuf || !count || ((first | count | fb.width | fb.height) & 7) || count > fb.height ||
        first > fb.height - count || fb.width > 1024 || !fb.width || fb.height > 1024 ||
        (fb.colorFmt != GPU_RB_RGB8 && fb.colorFmt != GPU_RB_RGBA8) ||
        (fb.depthBuf && fb.depthFmt != GPU_RB_DEPTH24_STENCIL8)) {
        return false;
    }
    const bool rgb = fb.colorFmt == GPU_RB_RGB8;
    const unsigned pixels = fb.width * count, offset = fb.width * (fb.height - first - count);
    const unsigned stride = rgb ? 3 : 4;
    auto* color = static_cast<u32*>(fb.colorBuf) + offset * stride / 4;
    auto* depth = fb.depthBuf ? static_cast<u32*>(fb.depthBuf) + offset : nullptr;
    return R_SUCCEEDED(GX_MemoryFill(
        color, colour, color + pixels * stride / 4,
        GX_FILL_TRIGGER | (rgb ? GX_FILL_24BIT_DEPTH : GX_FILL_32BIT_DEPTH), depth, 0,
        depth ? depth + pixels : nullptr, depth ? GX_FILL_TRIGGER | GX_FILL_32BIT_DEPTH : 0));
}

void output(Target* target, gfxScreen_t screen, gfx3dSide_t side, u32 flags) noexcept {
    const unsigned i = slot(screen, side);
    unlink(links[i]);
    if (!target) {
        return;
    }
    unlink(target);
    links[i] = target;
    target->screen = screen;
    target->side = side;
    target->transferFlags = flags;
    target->linked = true;
}

Target* lcd(unsigned width, unsigned height) noexcept {
    if (width != 240 || (height != 400 && height != 320)) {
        return nullptr;
    }
    auto* storage = std::malloc(sizeof(Target));
    if (!storage) {
        return nullptr;
    }
    auto* result = new (storage) Target{};
    auto& fb = result->frameBuf;
    fb.width = width;
    fb.height = height;
    fb.colorFmt = GPU_RB_RGB8;
    fb.colorBuf = vramAlloc(width * height * 3);
    if (!fb.colorBuf) {
        result->~Target();
        std::free(result);
        return nullptr;
    }
    result->ownsColor = true;
    return result;
}

Target* surface(Sampler* sampler, bool depth) noexcept {
    if (!sampler || !sampler->data || sampler->fmt != GPU_RGBA8 || !powerOfTwo(sampler->width) ||
        !powerOfTwo(sampler->height)) {
        return nullptr;
    }
    auto* storage = std::malloc(sizeof(Target));
    if (!storage) {
        return nullptr;
    }
    auto* result = new (storage) Target{};
    auto& fb = result->frameBuf;
    fb.width = sampler->width;
    fb.height = sampler->height;
    fb.colorBuf = sampler->data;
    if (depth) {
        const auto bytes = fb.width * fb.height * 4;
        fb.depthBuf = vramAllocAt(bytes, VRAM_ALLOC_B);
        if (!fb.depthBuf) {
            fb.depthBuf = vramAllocAt(bytes, VRAM_ALLOC_A);
        }
        if (!fb.depthBuf) {
            result->~Target();
            std::free(result);
            return nullptr;
        }
    }
    return result;
}

void destroy(Target* target) noexcept {
    if (!target || recording || open || !idle()) {
        return;
    }
    unlink(target);
    if (target->ownsColor) {
        vramFree(target->frameBuf.colorBuf);
    }
    if (target->frameBuf.depthBuf) {
        vramFree(target->frameBuf.depthBuf);
    }
    target->~Target();
    std::free(target);
}

bool texture(Sampler* sampler, unsigned w, unsigned h, GPU_TEXCOLOR fmt, bool vram) noexcept {
    if (!sampler || sampler->data || !powerOfTwo(w) || !powerOfTwo(h) ||
        (fmt != GPU_RGBA8 && fmt != GPU_A4)) {
        return false;
    }
    const unsigned bytes = fmt == GPU_A4 ? w * h / 2 : w * h * 4;
    void* data = vram ? vramAlloc(bytes) : linearMemAlign(bytes, 128);
    if (!data) {
        return false;
    }
    *sampler = {data, u16(w), u16(h), fmt, vram, 0, 0};
    return true;
}

void release(Sampler* sampler) noexcept {
    if (!sampler || !sampler->data || failed) {
        return;
    }
    if (sampler->vram) {
        vramFree(sampler->data);
    } else {
        linearFree(sampler->data);
    }
    *sampler = {};
}
} // namespace citrogx::ds::video
