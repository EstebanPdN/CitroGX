#include <citrogx/detail/queue.hpp>
#include <citrogx/detail/transfer.hpp>
#include "citrogx/raster.h"
#include "citrogx/native_format.h"
#include "citrogx_raster_shbin.h"
#include "words.hpp"

#include <algorithm>
#include <cmath>

namespace {
using namespace citrogx;

constexpr unsigned kWords = 32768, kQuads = 1024, kJobs = 64;
constexpr u32 kBase = 0x18000000;
static_assert(sizeof(CgxRasterVertex) == 16);
struct Raster {
    gxCmdEntry_s jobs[kJobs];
    gxCmdQueue_s queue;
    LightEvent done;
    CgxTexture lcd[2];
    u32 program[1024], programSize, scale;
    u32* storage;
    Words list;
    CgxRasterVertex* vertices;
    unsigned used, first, screens;
    const CgxTexture* batch;
    bool argb, tint, active, failed, configured, target, rotated, pending;
} g{};

bool reject() {
    g.failed = true;
    return false;
}

bool loadProgram() {
    auto* file = DVLB_ParseFile((u32*)citrogx_raster_shbin, citrogx_raster_shbin_size);
    if (!file) {
        return false;
    }
    shaderProgram_s shader{};
    bool ok = false;
    if (R_SUCCEEDED(shaderProgramInit(&shader))) {
        if (file->numDVLE && R_SUCCEEDED(shaderProgramSetVsh(&shader, file->DVLE))) {
            const int index = shaderInstanceGetUniformLocation(shader.vertexShader, "extent");
            u32 *buffer, size, offset;
            GPUCMD_GetBuffer(&buffer, &size, &offset);
            GPUCMD_SetBuffer(g.program, sizeof(g.program) / 4, 0);
            const Result result = shaderProgramUse(&shader);
            GPUCMD_GetBuffer(nullptr, nullptr, &g.programSize);
            GPUCMD_SetBuffer(buffer, size, offset);
            g.scale = index;
            ok = index >= 0 && R_SUCCEEDED(result) && g.programSize && g.programSize <= 1024;
        }
        shaderProgramFree(&shader);
    }
    DVLB_Free(file);
    return ok;
}

// The queue can report idle before the completion callback finishes.
// Publish the fence only after both requested swaps.
void completed(gxCmdQueue_s*) {
    if (g.screens & 1) {
        gfxScreenSwapBuffers(GFX_TOP, false);
    }
    if (g.screens & 2) {
        gfxScreenSwapBuffers(GFX_BOTTOM, false);
    }
    LightEvent_Signal(&g.done);
}

bool allocate(CgxTexture& t, unsigned w, unsigned h, GPU_TEXCOLOR format, bool vram) {
    const unsigned bytes = w * h * (format == GPU_RGBA8 ? 4 : 2);
    void* data = vram ? vramMemAlign(bytes, 128) : linearMemAlign(bytes, 128);
    if (!data) {
        return false;
    }
    t = {data, w, h, bytes, format, vram};
    return true;
}

void startState(Words& w) {
    w.one(reg::DepthFormat, 3);
    w.one(reg::PictureBlock32, 0);
    w.one(reg::DepthMapEnable, 1);
    w.one(reg::DepthMapScale, float24(-1.f));
    w.one(reg::DepthMapScale + 1, 0);
    w.one(reg::FaceCulling, 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::BlendColor, 0);
    w.one(reg::LogicOperation, 0);
    w.one(reg::ColorOperation, native::kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, 0);
    w.one(reg::ClipPlane, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::Unit0Shadow, 1);
    w.one(reg::CombinerBufferColor, 0);
    w.copy(g.program, g.programSize);
    w.one(reg::VertexBase, kBase >> 3);
    // short4 position, short2 UV, ubyte4 color.
    const u32 format[]{0xD6E, 2u << 28};
    const u32 buffers[36]{0, 0x210, 16u << 16 | 3u << 28};
    w.run(reg::VertexFormatLow, format, 2);
    w.run(reg::VertexBuffer0, buffers, 36);
    w.one(reg::VertexInput, 0xA0000002, 0xB);
    w.one(reg::AttributeCount, 2);
    const u32 order[]{0x210, 0};
    w.run(reg::VertexPermutation, order, 2);
}

void sampler(Words& w, unsigned unit, const CgxTexture& t) {
    const u32 values[]{0, t.width << 16 | t.height, 0, 0, osConvertVirtToPhys(t.data) >> 3};
    w.run(reg::kUnitBorder[unit], values, 5);
    w.one(reg::kUnitType[unit], t.format);
}

bool triangles(const CgxMaterial& m, const CgxTexture* a, const CgxTexture* b,
               const CgxRasterVertex* vertices, unsigned count) {
    Words& w = g.list;
    if (!w.room(80) || (a && !a->data) || (b && !b->data)) {
        return reject();
    }
    if (a) {
        sampler(w, 0, *a);
    }
    if (b) {
        sampler(w, 1, *b);
    }
    w.one(reg::UnitConfig, 1u << 16, 4);
    w.one(reg::UnitConfig, 0x1000 | (a ? 1 : 0) | (b ? 2 : 0), 0xB);
    for (unsigned i = 0; i < 6; ++i) {
        const auto& s = m.stage[i];
        const u32 stage[]{s.source, s.operand, s.combiner, s.color, s.scale};
        w.run(reg::kStage[i], stage, 5);
    }
    w.one(reg::CombinerBuffer, m.update);
    w.one(reg::BlendFunction, m.blend);
    const u32 tests[]{m.alpha, m.stencil, m.stencilOp, m.depth};
    w.run(reg::AlphaTest, tests, 4);
    const u32 base = osConvertVirtToPhys(vertices);
    if (base < kBase || count > (UINT32_MAX - base) / sizeof(*vertices)) {
        return reject();
    }
    u32 address = base - kBase;
    while (count) {
        if (!w.room(24)) {
            return reject();
        }
        const unsigned n = std::min(count, 32766u);
        w.one(reg::VertexBuffer0, address);
        w.one(reg::PrimitiveConfig, 0, 2);
        w.one(reg::PrimitiveRestart, 1);
        w.one(reg::IndexBuffer, 0x80000000);
        w.one(reg::VertexCount, n);
        w.one(reg::FirstVertex, 0);
        w.one(reg::GeometryConfig2, 1, 1);
        w.one(reg::StartDraw, 0, 1);
        w.one(reg::DrawArrays, 1);
        w.one(reg::StartDraw, 1, 1);
        w.one(reg::GeometryConfig2, 0, 1);
        w.one(reg::VertexFunction, 1);
        address += n * sizeof(*vertices);
        count -= n;
    }
    return true;
}

bool flushBatch() {
    if (g.first == g.used) {
        return true;
    }
    auto m = cgxMaterial();
    if (!g.batch) {
        m.stage[0].source = 0;
        m.blend = native::blendWord(native::Factor::SourceAlpha, native::Factor::OneMinusSourceAlpha);
    } else if (g.argb) {
        // 0xAARRGGBB uploaded as RGBA8 samples as (A,R,G,B).
        constexpr u32 source = GPU_TEXTURE0 | GPU_CONSTANT << 4 | GPU_PREVIOUS << 8 | GPU_CONSTANT << 16;
        m.stage[0] = {source, GPU_TEVOP_RGB_SRC_G, GPU_MODULATE, 0xFF0000FF, 0};
        m.stage[1] = {source, GPU_TEVOP_RGB_SRC_B, GPU_MULTIPLY_ADD, 0xFF00FF00, 0};
        m.stage[2] = {source, GPU_TEVOP_RGB_SRC_ALPHA, GPU_MULTIPLY_ADD, 0xFFFF0000, 0};
    } else {
        m.stage[0].source = GPU_TEXTURE0 | GPU_TEXTURE0 << 16;
        // The second RGB source is the primary color (zero). Keep REPLACE
        // for all-white batches and use one MODULATE for a mixed batch.
        if (g.tint) {
            m.stage[0].combiner = GPU_MODULATE;
        }
    }
    const unsigned first = g.first;
    g.first = g.used;
    g.tint = false;
    return triangles(m, g.batch, nullptr, g.vertices + first, g.used - first);
}

bool split() {
    if (g.failed || !flushBatch()) {
        return false;
    }
    auto& w = g.list;
    if (w.size()) {
        if (!w.room(10) || g.queue.numEntries == kJobs) {
            return reject();
        }
        w.one(reg::PictureFlush, 1);
        w.one(reg::PictureInvalidate, 1);
        w.one(reg::EarlyDepthClear, 1);
        w.finish();
        GX_ProcessCommandList(w.data(), w.size() * 4, GX_CMDLIST_FLUSH);
        w = Words(w.at(), g.storage + kWords);
    }
    return true;
}

bool quad(const CgxTexture* t, bool argb, int x, int y, int w, int h, int u, int v, int s, int r,
          u32 color) {
    if (!g.active || !g.target || g.failed || g.used == kQuads * 6 || w <= 0 || h <= 0 ||
        x < -32767 || y < -32767 || x > 32767 || y > 32767 || w > 32767 - x || h > 32767 - y ||
        (g.rotated && y < 240 - 32767)) {
        return reject();
    }
    if ((g.batch != t || g.argb != argb) && !flushBatch()) {
        return false;
    }
    g.batch = t;
    g.argb = argb;
    auto vertex = [&](int px, int py, int a, int b) -> CgxRasterVertex {
        return {s16(g.rotated ? 240 - py : px), s16(g.rotated ? px : py), 1, 1, s16(a), s16(b),
                u8(color), u8(color >> 8), u8(color >> 16), u8(color >> 24)};
    };
    auto* out = g.vertices + g.used;
    out[0] = vertex(x, y, u, v);
    out[1] = vertex(x + w, y, s, v);
    out[2] = vertex(x, y + h, u, r);
    out[3] = out[2];
    out[4] = out[1];
    out[5] = vertex(x + w, y + h, s, r);
    g.used += 6;
    return true;
}

bool blit(const CgxTexture* t, bool argb, int x, int y, int w, int h, float sx, float sy, float sw,
          float sh, u32 color) {
    if (!t || !t->data || !(sx >= 0 && sy >= 0 && sw > 0 && sh > 0 && sx + sw <= t->width &&
                            sy + sh <= t->height)) {
        return reject();
    }
    const float dx = 4096.f / t->width, dy = 4096.f / t->height;
    return quad(t, argb, x, y, w, h, int(sx * dx + .5f), 4096 - int(sy * dy + .5f),
                int((sx + sw) * dx + .5f), 4096 - int((sy + sh) * dy + .5f), color);
}
} // namespace

bool cgxInit() {
    if (g.storage || !citrogx::detail::acquire(citrogx::detail::Owner::Raster)) {
        return false;
    }
    if (!loadProgram()) {
        citrogx::detail::release(citrogx::detail::Owner::Raster);
        return false;
    }
    g.storage = static_cast<u32*>(linearMemAlign(kWords * 4, 128));
    g.vertices = static_cast<CgxRasterVertex*>(linearMemAlign(kQuads * 6 * sizeof(*g.vertices), 128));
    if (!g.storage || !g.vertices || !allocate(g.lcd[0], 240, 400, GPU_RGB565, true) ||
        !allocate(g.lcd[1], 240, 320, GPU_RGB565, true)) {
        cgxShutdown();
        return false;
    }
    g.queue.entries = g.jobs;
    g.queue.maxEntries = kJobs;
    gxCmdQueueSetCallback(&g.queue, completed, nullptr);
    LightEvent_Init(&g.done, RESET_STICKY);
    return true;
}

void cgxShutdown() {
    if (g.active) {
        GX_BindQueue(nullptr);
        g.active = false;
    }
    cgxWait(-1);
    cgxTextureFree(&g.lcd[0]);
    cgxTextureFree(&g.lcd[1]);
    if (g.storage) {
        linearFree(g.storage);
    }
    if (g.vertices) {
        linearFree(g.vertices);
    }
    g = {};
    citrogx::detail::release(citrogx::detail::Owner::Raster);
}

bool cgxWait(int64_t timeoutNs) {
    if (g.active) {
        return false;
    }
    if (g.pending) {
        if (timeoutNs < 0) {
            LightEvent_Wait(&g.done);
        } else if (LightEvent_WaitTimeout(&g.done, timeoutNs) && !LightEvent_TryWait(&g.done)) {
            return false;
        }
        gxCmdQueueStop(&g.queue);
        g.pending = false;
    }
    return true;
}

bool cgxBegin() {
    if (!g.storage || !cgxWait(-1)) {
        return false;
    }
    gxCmdQueueClear(&g.queue);
    GX_BindQueue(&g.queue);
    g.used = g.first = g.screens = 0;
    g.batch = nullptr;
    g.active = true;
    g.configured = g.failed = g.target = g.rotated = g.tint = false;
    g.list = Words(g.storage, g.storage + kWords);
    return true;
}

bool cgxEnd() {
    if (!g.active) {
        return false;
    }
    split();
    const unsigned bytes = g.used * sizeof(*g.vertices);
    if (bytes && R_FAILED(svcStoreProcessDataCache(CUR_PROCESS_HANDLE, (u32)g.vertices, bytes)) &&
        R_FAILED(GSPGPU_FlushDataCache(g.vertices, bytes))) {
        reject();
    }
    for (unsigned n = 0; !g.failed && n < 2; ++n) {
        if (!(g.screens & (1u << n))) {
            continue;
        }
        const auto screen = gfxScreen_t(n);
        while (gspIsPresentPending(n)) {
            gspWaitForVBlank();
        }
        auto* pixels = reinterpret_cast<u32*>(gfxGetFramebuffer(screen, GFX_LEFT, nullptr, nullptr));
        const auto& t = g.lcd[n];
        const u32 dim = GX_BUFFER_DIM(t.width, t.height);
        if (!pixels || g.queue.numEntries == kJobs) {
            reject();
            break;
        }
        GX_DisplayTransfer(static_cast<u32*>(t.data), dim, pixels, dim,
                           GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB565) |
                               GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565));
    }
    GX_BindQueue(nullptr);
    g.active = false;
    if (g.failed) {
        return false;
    }
    if (g.queue.numEntries) {
        LightEvent_Clear(&g.done);
        g.pending = true;
        gxCmdQueueRun(&g.queue);
    }
    return true;
}

bool cgxTextureInit(CgxTexture* texture, unsigned width, unsigned height, GPU_TEXCOLOR format,
                    bool vram) {
    auto valid = [](unsigned n) { return n >= 8 && n <= 1024 && !(n & (n - 1)); };
    return texture && !texture->data && valid(width) && valid(height) &&
           (format == GPU_RGBA8 || format == GPU_RGB565 || format == GPU_RGBA5551) &&
           allocate(*texture, width, height, format, vram);
}

void cgxTextureFree(CgxTexture* t) {
    if (t && t->data) {
        if (t->vram) {
            vramFree(t->data);
        } else {
            linearFree(t->data);
        }
        *t = {};
    }
}

bool cgxTransfer(const void* source, uint32_t sourceDim, void* destination, uint32_t destinationDim,
                 uint32_t flags) {
    if (!source || !destination || !sourceDim || !citrogx::detail::transfers(destinationDim)) {
        return reject();
    }
    const bool sync = !g.active;
    if (sync && !cgxBegin()) {
        return false;
    }
    if (!split() || g.queue.numEntries == kJobs) {
        return reject();
    }
    GX_DisplayTransfer((u32*)source, sourceDim, (u32*)destination, destinationDim, flags);
    return !sync || (cgxEnd() && cgxWait(-1));
}

bool cgxTarget(const CgxTexture* color, void* depth, unsigned width, unsigned height, bool clear) {
    if (!g.active || !color || !color->vram || !color->data || !width || !height ||
        width > color->width || height > color->height || !split()) {
        return reject();
    }
    auto& w = g.list;
    if (!w.room(64 + (g.configured ? 0 : g.programSize + 128))) {
        return reject();
    }
    if (clear) {
        if (g.queue.numEntries == kJobs) {
            return reject();
        }
        auto* p = static_cast<u32*>(color->data);
        auto* z = static_cast<u32*>(depth);
        GX_MemoryFill(p, 0, p + color->size / 4, GX_FILL_TRIGGER | GX_FILL_32BIT_DEPTH, z, 0,
                      z ? z + color->width * color->height : nullptr,
                      z ? GX_FILL_TRIGGER | GX_FILL_32BIT_DEPTH : 0);
    }
    const u32 size = 0x01000000 | (color->height - 1) << 12 | color->width;
    const u32 place[]{depth ? osConvertVirtToPhys(depth) >> 3 : 0, osConvertVirtToPhys(color->data) >> 3,
                      size};
    w.one(reg::PictureInvalidate, 1);
    w.run(reg::DepthPlace, place, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, color->format == GPU_RGBA8 ? 2 : u32(color->format) << 16);
    const u32 access[]{15, 15, depth ? 3u : 0u, depth ? 3u : 0u};
    w.run(reg::ColorRead, access, 4);
    if (!g.configured) {
        startState(w);
        g.configured = true;
    }
    const unsigned low = color->height - height;
    const u32 viewport[]{float24(width / 2.f), float31(2.f / width) << 1, float24(height / 2.f),
                         float31(2.f / height) << 1};
    const u32 clip[]{GPU_SCISSOR_NORMAL, low << 16, (color->height - 1) << 16 | (width - 1)};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, low << 16);
    w.run(reg::ScissorMode, clip, 3);
    const float extent[][4]{{2.f / width, -2.f / height, -1.f / 32768.f, 1.f}};
    w.rows(g.scale, 1, extent);
    g.target = true;
    g.rotated = false;
    return true;
}

bool cgxScreen(gfxScreen_t screen, bool clear) {
    if ((screen != GFX_TOP && screen != GFX_BOTTOM) || gfxGetScreenFormat(screen) != GSP_RGB565_OES) {
        return reject();
    }
    const auto& t = g.lcd[screen];
    if (!cgxTarget(&t, nullptr, t.width, t.height, clear)) {
        return false;
    }
    g.screens |= 1u << screen;
    g.rotated = true;
    return true;
}

CgxMaterial cgxMaterial() {
    CgxMaterial m{};
    for (auto& stage : m.stage) {
        stage = {0x000F000F, 0, 0, 0xFFFFFFFF, 0};
    }
    m.alpha = 0x10;
    m.depth = native::kWriteColor | native::kWriteAlpha;
    m.blend = native::kNoBlend;
    return m;
}

bool cgxDraw(const CgxMaterial* m, const CgxTexture* a, const CgxTexture* b, const CgxRasterVertex* v,
             unsigned count) {
    if (!g.active || !g.target || g.failed || !m || !v || !count || count % 3 || !flushBatch()) {
        return reject();
    }
    return triangles(*m, a, b, v, count);
}

bool cgxRect(int x, int y, int w, int h, uint32_t rgba) {
    return quad(nullptr, false, x, y, w, h, 0, 0, 0, 0, rgba);
}

bool cgxBlit(const CgxTexture* t, bool argb, int x, int y, int w, int h, float sx, float sy, float sw,
             float sh) {
    return blit(t, argb, x, y, w, h, sx, sy, sw, sh, 0xFFFFFFFF);
}

bool cgxBlitTint(const CgxTexture* t, int x, int y, int w, int h, float sx, float sy, float sw,
                 float sh, uint32_t rgb) {
    const u32 color = rgb | 0xFF000000u;
    if (!blit(t, false, x, y, w, h, sx, sy, sw, sh, color)) {
        return false;
    }
    // blit() has already flushed any previous texture.
    g.tint |= color != 0xFFFFFFFF;
    return true;
}
