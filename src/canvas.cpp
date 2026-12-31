// A single-threaded path for ports that already batch indexed sprites.
#include <citrogx/detail/queue.hpp>
#include <citrogx/detail/transfer.hpp>
#include "citrogx/canvas.h"
#include "citrogx/native_format.h"
#include "words.hpp"
#include <3ds.h>
#include <cmath>
#include <cstring>

extern "C" {
#include "citrogx_canvas_shbin.h"
}

namespace {
using namespace citrogx;
constexpr unsigned kBase = 0x18000000, kQuads = 1536, kJobs = 64;
static_assert(sizeof(CgxVertex) == 16);
struct Canvas {
    gxCmdEntry_s jobs[kJobs];
    gxCmdQueue_s queue;
    u32 *commands, *end;
    Words w;
    u32 program[512], programSize;
    CgxVertex* quads;
    u16* indices;
    unsigned used, pending, screens;
    LightEvent done;
    bool active, submitted, failed, rotated, started, bound, havePaint;
    const CgxImage* target;
    CgxPaint last;
    u32 tests[4];
    void* small[kJobs]; // Tiles of uploads below the size of a transfer, until the frame is complete.
    unsigned smallCount;
} c;

bool fail() {
    c.failed = true;
    return false;
}

bool space(unsigned words) {
    return (c.active && !c.failed && c.w.room(words + 8)) || fail();
}

bool job() {
    return (c.active && !c.failed && c.queue.numEntries < kJobs) || fail();
}

bool clean(const void* p, unsigned size) {
    return !size || R_SUCCEEDED(svcStoreProcessDataCache(CUR_PROCESS_HANDLE, u32(p), size)) ||
           R_SUCCEEDED(GSPGPU_FlushDataCache(p, size));
}

void freeSmall() {
    while (c.smallCount) {
        linearFree(c.small[--c.smallCount]);
    }
}

// Tile a small picture with the CPU. The copy unit has no minimum of 64 x 64 pixels.
bool copySmall(const CgxImage* image, const u32* pixels, unsigned rows) {
    const unsigned bytes = image->width * rows * (image->format == CGX_RGBA8 ? 4 : 2);
    void* tiles = linearMemAlign(bytes, 16);
    if (!tiles) {
        return false;
    }
    c.small[c.smallCount++] = tiles; // One per job at most.
    if (image->format == CGX_RGBA8) {
        detail::tile(static_cast<u32*>(tiles), pixels, image->width, rows, [](u32 p) { return p; });
    } else if (image->format == CGX_RGBA5551) {
        detail::tile(static_cast<u16*>(tiles), pixels, image->width, rows, [](u32 p) {
            return u16((p >> 16 & 0xF800) | (p >> 13 & 0x07C0) | (p >> 10 & 0x003E) | (p >> 7 & 1));
        });
    } else {
        detail::tile(static_cast<u16*>(tiles), pixels, image->width, rows, [](u32 p) {
            return u16((p >> 16 & 0xF800) | (p >> 13 & 0x07E0) | (p >> 11 & 0x001F));
        });
    }
    return clean(tiles, bytes) &&
           R_SUCCEEDED(GX_TextureCopy(static_cast<u32*>(tiles), 0, static_cast<u32*>(image->data), 0,
                                      bytes, 8));
}

// Assemble the shader setup once. No command decoding in the frame loop.
bool shader() {
    DVLB_s* file = DVLB_ParseFile((u32*)citrogx_canvas_shbin, citrogx_canvas_shbin_size);
    if (!file) {
        return false;
    }
    shaderProgram_s program{};
    bool ok = false;
    if (R_SUCCEEDED(shaderProgramInit(&program))) {
        if (R_SUCCEEDED(shaderProgramSetVsh(&program, file->DVLE))) {
            u32 *previous, size, offset;
            GPUCMD_GetBuffer(&previous, &size, &offset);
            GPUCMD_SetBuffer(c.program, sizeof c.program / sizeof(u32), 0);
            ok = R_SUCCEEDED(shaderProgramUse(&program));
            GPUCMD_GetBuffer(nullptr, nullptr, &c.programSize);
            GPUCMD_SetBuffer(previous, size, offset);
        }
        shaderProgramFree(&program);
    }
    DVLB_Free(file);
    return ok && c.programSize && c.programSize <= sizeof c.program / sizeof(u32);
}

// The queue reports idle before this callback ends. Signal only after the swaps, which read `screens`.
void complete(gxCmdQueue_s*) {
    if (c.screens & 1) {
        gfxScreenSwapBuffers(GFX_TOP, false);
    }
    if (c.screens & 2) {
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
    }
    LightEvent_Signal(&c.done);
}

bool split() {
    if (!c.w.size()) {
        return true;
    }
    if (!job() || !c.w.room(8)) {
        return fail();
    }
    c.w.one(reg::PictureFlush, 1);
    c.w.one(reg::PictureInvalidate, 1);
    c.w.finish();
    if (R_FAILED(GX_ProcessCommandList(c.w.data(), c.w.size() * 4, 0))) {
        return fail();
    }
    c.w = Words(c.w.at(), c.end);
    return true;
}

void stage(unsigned n, u32 sources, u32 operands = 0, u32 function = 0, u32 color = 0) {
    const u32 values[]{sources, operands, function, color, 0};
    c.w.run(reg::kStage[n], values, 5);
}

void setup() {
    auto& w = c.w;
    w.one(reg::PictureBlock32, 0);
    w.one(reg::DepthMapEnable, 1);
    w.one(reg::DepthMapScale, float24(-1));
    w.one(reg::DepthMapScale + 1, 0);
    w.one(reg::FaceCulling, 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::LogicOperation, 0);
    w.one(reg::ColorOperation, native::kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, 0);
    w.one(reg::EarlyDepthFunction, 0, 1);
    w.one(reg::EarlyDepthData, 0, 7);
    w.one(reg::ClipPlane, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::Unit0Shadow, 1);
    w.one(reg::CombinerBuffer, 0);
    for (unsigned n = 3; n < 6; ++n) {
        stage(n, 0x000F000F);
    }
    w.copy(c.program, c.programSize);
    const float scale[][4]{{1.f / 4096, 1.f / 4096, 0, 0}};
    w.rows(1, 1, scale);
    w.one(reg::VertexBase, kBase >> 3);
    static constexpr u32 empty[36]{};
    w.run(reg::VertexBuffer0, empty, 36);
    w.one(reg::VertexInput, 0xA0000001, 0xB);
    w.one(reg::AttributeCount, 1);
    const u32 order[]{0x10, 0}, layout[]{0x6B, 1u << 28};
    w.run(reg::VertexPermutation, order, 2);
    w.run(reg::VertexFormatLow, layout, 2);
    c.started = true;
}

bool vertices(const CgxVertex* data) {
    u32 addr = osConvertVirtToPhys(data);
    if (addr < kBase || (addr & 3)) {
        return fail();
    }
    const u32 buffer[]{addr - kBase, 0x10, 2u << 28 | sizeof(CgxVertex) << 16};
    c.w.run(reg::VertexBuffer0, buffer, 3);
    return true;
}

unsigned format(const CgxImage* image) {
    return image->format == CGX_RGBA8      ? GPU_RGBA8
           : image->format == CGX_RGBA5551 ? GPU_RGBA5551
                                           : GPU_RGB565;
}

unsigned transfer(const CgxImage* image) {
    return image->format == CGX_RGBA8      ? GX_TRANSFER_FMT_RGBA8
           : image->format == CGX_RGBA5551 ? GX_TRANSFER_FMT_RGB5A1
                                           : GX_TRANSFER_FMT_RGB565;
}

bool texture(const CgxImage* image, bool linear) {
    if (!image) {
        c.w.one(reg::UnitConfig, 0x1000, 0xB);
        return true;
    }
    if (!image->data || image->data == c.target->data || (image->width & (image->width - 1)) ||
        (image->height & (image->height - 1))) {
        return fail();
    }
    const u32 unit[]{0, image->width << 16 | image->height, linear ? 6u : 0u, 0,
                     osConvertVirtToPhys(image->data) >> 3};
    c.w.run(reg::kUnitBorder[0], unit, 5);
    c.w.one(reg::kUnitType[0], format(image));
    c.w.one(reg::UnitConfig, 1u << 16, 4);
    c.w.one(reg::UnitConfig, 0x1001, 0xB);
    return true;
}

void offset(float x, float y) {
    const float position[][4]{{x, y, 0, 0}};
    c.w.rows(0, 1, position);
}

// Batch adjacent rectangles of the same solid color. Each run uses one draw.
void flushRects() {
    if (!c.pending) {
        return;
    }
    if (!c.w.indexed(osConvertVirtToPhys(c.indices + (c.used - c.pending) * 6) - kBase,
                     c.pending * 6)) {
        fail();
    }
    c.pending = 0;
}
} // namespace

bool cgxCanvasInit(unsigned bytes) {
    if (c.commands || bytes < 4096 || (bytes & 15) || !citrogx::detail::acquire(citrogx::detail::Owner::Canvas)) {
        return false;
    }
    if (!shader()) {
        citrogx::detail::release(citrogx::detail::Owner::Canvas);
        return false;
    }
    c.commands = static_cast<u32*>(linearMemAlign(bytes, 128));
    c.quads = static_cast<CgxVertex*>(linearMemAlign(kQuads * 4 * sizeof(CgxVertex), 128));
    c.indices = static_cast<u16*>(linearMemAlign(kQuads * 6 * sizeof(u16), 128));
    if (!c.commands || !c.quads || !c.indices) {
        cgxCanvasExit();
        return false;
    }
    for (unsigned i = 0; i < kQuads * 6; ++i) {
        static constexpr unsigned order[]{0, 1, 2, 2, 1, 3};
        c.indices[i] = 4 * (i / 6) + order[i % 6];
    }
    if (!clean(c.indices, kQuads * 6 * sizeof(u16))) {
        cgxCanvasExit();
        return false;
    }
    c.end = c.commands + bytes / 4;
    c.queue.entries = c.jobs;
    c.queue.maxEntries = kJobs;
    gxCmdQueueSetCallback(&c.queue, complete, nullptr);
    LightEvent_Init(&c.done, RESET_STICKY);
    return true;
}

void cgxCanvasWait() {
    if (c.submitted) {
        LightEvent_Wait(&c.done);
        gxCmdQueueStop(&c.queue);
        c.submitted = false;
    }
    if (!c.active) { // An open frame has not given its jobs to the GPU yet.
        freeSmall();
    }
}

void cgxCanvasExit() {
    cgxCanvasWait();
    if (c.active) {
        GX_BindQueue(nullptr);
    }
    freeSmall();
    if (c.indices) {
        linearFree(c.indices);
    }
    if (c.quads) {
        linearFree(c.quads);
    }
    if (c.commands) {
        linearFree(c.commands);
    }
    c = {};
    citrogx::detail::release(citrogx::detail::Owner::Canvas);
}

bool cgxCanvasBegin(bool sync) {
    if (!c.commands || c.active) {
        return false;
    }
    cgxCanvasWait();
    if (sync) {
        gspWaitForVBlank();
    }
    gxCmdQueueClear(&c.queue);
    GX_BindQueue(&c.queue);
    c.active = true;
    c.started = c.failed = c.bound = false;
    c.target = nullptr;
    c.w = Words(c.commands, c.end);
    c.used = c.pending = c.screens = 0;
    return true;
}

bool cgxCanvasEnd() {
    if (!c.active) {
        return false;
    }
    flushRects();
    bool ok = !c.failed && split();
    GX_BindQueue(nullptr);
    c.active = false;
    c.target = nullptr;
    c.bound = false;
    if (!ok || !clean(c.commands, (c.w.at() - c.commands) * 4) ||
        !clean(c.quads, c.used * 4 * sizeof(CgxVertex))) {
        return false;
    }
    if (c.queue.numEntries) {
        c.submitted = true;
        LightEvent_Clear(&c.done);
        gxCmdQueueRun(&c.queue);
    }
    return true;
}

unsigned cgxCanvasWordsLeft() {
    return c.active && !c.failed ? unsigned(c.end - c.w.at()) : 0;
}

bool cgxImageInit(CgxImage* image, unsigned width, unsigned height, CgxFormat fmt, bool vram,
                  bool depth) {
    if (!image || !width || width > 1024 || !height || height > 1024 || ((width | height) & 7) ||
        unsigned(fmt) > CGX_RGB565 || (depth && !vram)) {
        return false;
    }
    const unsigned bytes = width * height * (fmt == CGX_RGBA8 ? 4 : 2);
    *image = {vram ? vramMemAlign(bytes, 128) : linearMemAlign(bytes, 128),
              nullptr,
              width,
              height,
              bytes,
              fmt,
              vram};
    if (image->data && depth) {
        image->depth = vramMemAlign(width * height * 4, 128);
    }
    if (!image->data || (depth && !image->depth)) {
        cgxImageFree(image);
        return false;
    }
    return true;
}

void cgxImageFree(CgxImage* image) {
    if (!image) {
        return;
    }
    if (image->depth) {
        vramFree(image->depth);
    }
    if (image->data) {
        (image->vram ? vramFree : linearFree)(image->data);
    }
    *image = {};
}

bool cgxCanvasUpload(const CgxImage* image, const void* pixels, unsigned pitch, unsigned rows) {
    flushRects();
    if (!image || !image->data || !pixels || (u32(pixels) & 7) || !osConvertVirtToPhys(pixels) ||
        pitch != image->width || !rows || rows > image->height || (rows & 7) || !split() || !job()) {
        return fail();
    }
    if (!detail::transfers(pitch, rows)) {
        return copySmall(image, static_cast<const u32*>(pixels), rows) || fail();
    }
    const u32 shape = GX_BUFFER_DIM(pitch, rows);
    return R_SUCCEEDED(GX_DisplayTransfer((u32*)pixels, shape, (u32*)image->data, shape,
                                          GX_TRANSFER_OUT_TILED(1) |
                                              GX_TRANSFER_OUT_FORMAT(transfer(image)))) ||
           fail();
}

bool cgxCanvasReadback(const CgxImage* image, void* pixels) {
    flushRects();
    if (!image || !image->data || !pixels || (u32(pixels) & 7) || !osConvertVirtToPhys(pixels) ||
        !detail::transfers(image->width, image->height) || !split() || !job()) {
        return fail();
    }
    const u32 shape = GX_BUFFER_DIM(image->width, image->height), fmt = transfer(image);
    return R_SUCCEEDED(GX_DisplayTransfer((u32*)image->data, shape, (u32*)pixels, shape,
                                          GX_TRANSFER_IN_FORMAT(fmt) | GX_TRANSFER_OUT_FORMAT(fmt))) ||
           fail();
}

bool cgxCanvasPresent(const CgxImage* image, bool top) {
    flushRects();
    const gfxScreen_t screen = top ? GFX_TOP : GFX_BOTTOM;
    const unsigned bit = top ? 1 : 2;
    if (!image || !image->data || image->width != 240 || image->height != (top ? 400u : 320u) ||
        gfxGetScreenFormat(screen) != GSP_RGB565_OES || (c.screens & bit) || !split() || !job()) {
        return fail();
    }
    // The last swap waits for a refresh. Until then, the LCD still reads the buffer that comes next.
    while (gspIsPresentPending(screen)) {
        gspWaitForVBlank();
    }
    u16 width, height;
    auto* dest = (u32*)gfxGetFramebuffer(screen, GFX_LEFT, &width, &height);
    if (!dest || width != image->width || height != image->height) {
        return fail();
    }
    const u32 shape = GX_BUFFER_DIM(width, height);
    if (R_FAILED(GX_DisplayTransfer((u32*)image->data, shape, dest, shape,
                                    GX_TRANSFER_IN_FORMAT(transfer(image)) |
                                        GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565)))) {
        return fail();
    }
    c.screens |= bit;
    return true;
}

bool cgxCanvasViewport(unsigned x, unsigned y, unsigned width, unsigned height) {
    if (!c.target || !width || !height || x >= c.target->width || y >= c.target->height ||
        width > c.target->width - x || height > c.target->height - y || !space(40)) {
        return fail();
    }
    flushRects();
    const u32 viewport[]{float24(width * .5f), float31(2.f / width) << 1, float24(height * .5f),
                         float31(2.f / height) << 1};
    c.w.run(reg::ViewportWidth, viewport, 4);
    c.w.one(reg::ViewportPlace, y << 16 | x);
    return true;
}

bool cgxCanvasTarget(const CgxImage* image, bool rotated, bool clear, u32 color) {
    if (!image || !image->data || !image->vram || !space(128 + (c.started ? 0 : c.programSize + 180))) {
        return fail();
    }
    flushRects();
    if (clear) {
        if (!split() || !job()) {
            return fail();
        }
        auto* start = (u32*)image->data;
        auto* z = (u32*)image->depth;
        const unsigned bits = image->format == CGX_RGBA8 ? GX_FILL_32BIT_DEPTH : GX_FILL_16BIT_DEPTH;
        if (R_FAILED(GX_MemoryFill(start, color, start + image->size / 4, bits | GX_FILL_TRIGGER, z, 0,
                                   z ? z + image->width * image->height : nullptr,
                                   z ? GX_FILL_32BIT_DEPTH | GX_FILL_TRIGGER : 0))) {
            return fail();
        }
    }
    auto& w = c.w;
    if (!c.started) {
        setup();
    } else if (w.size()) {
        w.one(reg::PictureFlush, 1);
    }
    w.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000 | (image->height - 1) << 12 | image->width;
    const u32 z = image->depth ? 3 : 0;
    const u32 locations[]{image->depth ? osConvertVirtToPhys(image->depth) >> 3 : 0,
                          osConvertVirtToPhys(image->data) >> 3, size};
    const u32 access[]{15, 15, z, z};
    w.run(reg::DepthPlace, locations, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, image->format == CGX_RGBA8 ? 2u : format(image) << 16);
    w.one(reg::DepthFormat, 3);
    w.run(reg::ColorRead, access, 4);
    w.one(reg::ScissorMode, 0);
    c.target = image;
    c.rotated = rotated;
    c.bound = false;
    return cgxCanvasViewport(0, 0, image->width, image->height);
}

bool cgxCanvasBind(const CgxImage* image, const CgxVertex* data) {
    if (!image || !data || !c.target || !space(80)) {
        return fail();
    }
    flushRects();
    if (!texture(image, false) || !vertices(data)) {
        return false;
    }
    stage(0, 0x00030003);
    stage(2, 0x000F000F);
    c.bound = true;
    c.havePaint = false;
    return true;
}

bool cgxCanvasTriangles(const CgxPaint* p, const u16* indices, unsigned count) {
    if (!c.bound || !p || !indices || !count || count % 3 || (p->mix && p->subtract) ||
        count > 0xffffffu || p->right > c.target->width || p->top > c.target->height ||
        p->left >= p->right || p->bottom >= p->top ||
        (!c.target->depth && (p->stencil || (p->writeMask & GPU_WRITE_DEPTH))) || !space(64)) {
        return fail();
    }
    const u32 addr = osConvertVirtToPhys(indices);
    if (addr < kBase || (addr & 1)) {
        return fail();
    }
    auto& w = c.w;
    const bool first = !c.havePaint;
    const auto& last = c.last;
    if (first || p->x != last.x || p->y != last.y) {
        offset(p->x, p->y);
    }
    if (first || p->left != last.left || p->bottom != last.bottom || p->right != last.right ||
        p->top != last.top) {
        const u32 scissor[]{3, p->left | p->bottom << 16, (p->right - 1) | (p->top - 1) << 16};
        w.run(reg::ScissorMode, scissor, 3);
    }
    if (first || p->mix != last.mix || p->constant != last.constant || p->subtract != last.subtract) {
        if (p->mix) {
            stage(1, 0x000F0EFE, 0x200, GPU_INTERPOLATE, p->constant);
        } else if (p->subtract) {
            stage(1, 0x000F00EF, 0, GPU_SUBTRACT, p->subtract);
        } else {
            stage(1, 0x000F000F);
        }
    }
    if (first || p->blend != last.blend || p->factors != last.factors) {
        w.one(reg::BlendColor, p->factors);
        // Source RGB times constant color, destination RGB times constant alpha.
        w.one(reg::BlendFunction, p->blend ? 0x01CA0000 : native::kNoBlend);
    }
    const u32 tests[]{p->alphaTest ? 0x61u : 0x10u,
                      p->stencil ? 1 | (p->stencilFunc & 7) << 4 | (p->writeStencil & 255) << 8 |
                                       (p->reference & 255) << 16 | (p->compareMask & 255) << 24
                                 : 0,
                      (p->passOp & 7) << 8, 1 | (p->depthFunc & 7) << 4 | (p->writeMask & 31) << 8};
    if (first || std::memcmp(c.tests, tests, sizeof tests)) {
        w.run(reg::AlphaTest, tests, 4);
        std::memcpy(c.tests, tests, sizeof tests);
    }
    if (!w.indexed(addr - kBase, count)) {
        return fail();
    }
    c.last = *p;
    c.havePaint = true;
    return true;
}

bool cgxCanvasQuad(const CgxImage* image, CgxRect src, CgxRect dst, bool linear, bool abgr, u32 color) {
    if (!c.target || c.used == kQuads || !space(128)) {
        return fail();
    }
    if (image && (!(src.x >= 0 && src.y >= 0 && src.w > 0 && src.h > 0) ||
                  !(src.x + src.w <= image->width && src.y + src.h <= image->height))) {
        return fail();
    }
    if (image || !c.pending || c.last.constant != color) {
        flushRects();
        if (!texture(image, linear) || !vertices(c.quads)) {
            return false;
        }
        c.bound = false;
        c.w.one(reg::ScissorMode, 0);
        offset(0, 0);
        const u32 tests[]{0x10, 0, 0, 0xF10};
        c.w.run(reg::AlphaTest, tests, 4);
        c.w.one(reg::BlendFunction, image ? native::kNoBlend
                                          : native::blendWord(native::Factor::SourceAlpha,
                                                              native::Factor::OneMinusSourceAlpha));
        if (image && abgr) {
            // Recover R,G,B from the sampled A,B,G channels. Force opacity.
            stage(0, 0x000E00E3, 2, GPU_MODULATE, 0xFF0000FF);
            stage(1, 0x000F0FE3, 12, GPU_MULTIPLY_ADD, 0xFF00FF00);
            stage(2, 0x000F0FE3, 8, GPU_MULTIPLY_ADD, 0xFFFF0000);
        } else {
            stage(0, image ? 0x00030003 : 0x000E000E, 0, 0, color);
            stage(1, 0x000F000F);
            stage(2, 0x000F000F);
        }
        c.last.constant = color;
    }
    if (!image) {
        src = {};
    }
    const float uScale = image ? 4096.f / image->width : 0, vScale = image ? 4096.f / image->height : 0;
    const float sx = 2.f / c.target->width, sy = 2.f / c.target->height;
    for (unsigned i = 0; i < 4; ++i) {
        const float x = dst.x + (i & 1 ? dst.w : 0), y = dst.y + (i & 2 ? dst.h : 0);
        const auto u = s16(std::lround((src.x + (i & 1 ? src.w : 0)) * uScale));
        const auto v = s16(std::lround(4096 - (src.y + (i & 2 ? src.h : 0)) * vScale));
        c.quads[c.used * 4 + i] = {c.rotated ? 1 - y * sx : x * sx - 1, 1 - (c.rotated ? x : y) * sy, 0,
                                   u, v};
    }
    ++c.used;
    ++c.pending;
    if (image) {
        flushRects();
    }
    return true;
}
