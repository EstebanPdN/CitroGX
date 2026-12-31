#pragma once
#include <citrogx/gx/context.hpp>

namespace citrogx::test {
inline bool gxContextContract() {
    using namespace citrogx::gx;
    struct Recorder {
        bool pending{}, dirty{};
        uint16_t queued{}, done{};
        void invalidateVertices() { dirty = true; }
        void fence(uint16_t id) {
            queued = id;
            pending = true;
        }
        bool busy() const { return pending; }
        uint16_t completed() const { return done; }
        void wait() {
            done = queued;
            pending = false;
        }
        bool palette(const state::GTlutObj& p, unsigned i) { return i == 0 && p.count == 16; }
        bool draw(const state::State& s, geometry::Primitive p, unsigned fmt, const void* data,
                  unsigned n, size_t stride) {
            return dirty && s.vcd[9] == 1 && p == geometry::Primitive::Triangles && fmt == 0 && data &&
                   n == 3 && stride == 4;
        }
        bool block(const state::State& s, const geometry::Block& b, const void*, size_t stride) {
            return b.vertices() == 3 && b.indices() == 3 && stride == 4 && s.num_stages == 1;
        }
        bool present(const state::State& s, bool clear) {
            return clear && s.copy_dst[0] == 400 && s.copy_src[2] == 640 && s.clear_z == 0xffffff;
        }
    } r;
    Context<Recorder> c(r);
    c.GXInit();
    if (c.GXSetMisc(0, 1) || c.GXSetDither(true) || !c.GXSetDither(false)) {
        return false;
    }
    c.GXSetDrawSync(42);
    if (!c.GXGetGPStatus().busy || c.GXReadDrawSync()) {
        return false;
    }
    c.GXDrawDone();
    if (c.GXReadDrawSync() != 42 || c.GXGetGPStatus().busy) {
        return false;
    }
    c.GXSetGPMetric(true);
    c.GXClearGPMetric();
    c.GXClearVtxDesc();
    c.GXInvalidateVtxCache();
    if (!c.GXSetVtxDesc(9, 1) || !c.GXSetVtxAttrFmt(0, 9, 1, 4, 0) || !c.GXSetArray(9, 1, 4) ||
        c.GXSetVtxAttrFmt(8, 9, 0, 0, 0)) {
        return false;
    }
    const float m[16]{1, 0, 0, 2, 0, 1, 0, 3, 0, 0, 1, 4, 0, 0, 0, 1};
    const float model[12]{1, 0, 0, 2, 0, 1, 0, 3, 0, 0, 1, 4};
    if (!c.GXSetTexCoordGen2(0, 1, 4, 0, false, 125) || !c.GXSetNumTexGens(1) ||
        !c.GXLoadPosMtxImm(model, 0) || !c.GXLoadNrmMtxImm(model, 0) ||
        !c.GXLoadTexMtxImm(m, 16, 64, false) || !c.GXSetCurrentMtx(0) ||
        c.GXLoadTexMtxImm(m, 16, 127, false) || c.GXLoadPosMtxImm(model, 62)) {
        return false;
    }
    c.GXSetProjection(m, true);
    c.GXSetViewport(0, 0, 400, 240, 0, 1);
    c.GXSetViewportJitter(0, 0, 400, 240, 0, 1, 0);
    c.GXSetScissor(0, 0, 400, 240);
    if (!c.GXSetCullMode(2) || c.snapshot().vp[1] != -.5f || c.snapshot().proj[3] != 3) {
        return false;
    }
    xf::Display d{640, 480, 480, 0, 0, 640, 480};
    if (!c.GXAdjustForOverscan(d, 8, 8, 0, 1) || d.width != 624) {
        return false;
    }
    c.GXSetDispCopySrc(0, 0, 640, 480);
    c.GXSetDispCopyDst(400, 240);
    c.GXSetCopyClear({255, 0, 0, 255}, 0xffffffff);
    const uint8_t weights[7]{1, 2, 3, 4, 5, 6, 7};
    c.GXSetCopyFilter(weights);
    if (c.snapshot().vfilter[6] != 7) {
        return false;
    }
    c.GXSetCopyFilter(nullptr);
    c.GXSetDispCopyGamma(0);
    if (c.GXSetDispCopyYScale(1.f) != 480) {
        return false;
    }
    state::LightObj light{};
    c.GXInitLightAttnK(light, 1, 0, 0);
    c.GXInitLightSpot(light, 45, 2);
    c.GXInitLightPos(light, 0, 1, 2);
    c.GXInitLightDir(light, 0, 0, 1);
    c.GXInitSpecularDir(light, 1, 0, 0);
    c.GXInitLightColor(light, {0, 255, 0, 255});
    if (!c.GXLoadLightObjImm(light, 2) || c.GXLoadLightObjImm(light, 3) ||
        !c.GXSetChanAmbColor(4, {0, 0, 0, 255}) || !c.GXSetChanMatColor(4, {255, 255, 255, 255}) ||
        !c.GXSetNumChans(1) || !c.GXSetChanCtrl(4, true, false, false, 2, 2, 1)) {
        return false;
    }
    state::GTexObj tex{};
    state::GTlutObj pal{};
    if (c.GXGetTexBufferSize(8, 8, texture::CI4, false, 0) != 32 ||
        !c.GXInitTexObj(tex, 0, 8, 8, texture::I4, 0, 0, false) ||
        !c.GXInitTexObjCI(tex, 1, 8, 8, texture::CI4, 1, 1, true, 0)) {
        return false;
    }
    c.GXInitTexObjLOD(tex, 1, 1, 0, 1, 0, 1);
    if (!c.GXLoadTexObj(tex, 0) || !c.GXInitTlutObj(pal, 2, texture::Palette565, 16) ||
        !c.GXLoadTlut(pal, 0)) {
        return false;
    }
    c.GXInvalidateTexAll();
    const float ind[6]{1, 0, 0, 0, 1, 0};
    MaterialStage material{};
    if (!c.GXSetIndTexMtx(1, ind, 0) || c.GXSetIndTexMtx(5, ind, 0) ||
        !c.GXSetIndTexCoordScale(0, 1, 1) || !c.GXSetIndTexOrder(0, 0, 1) || !c.GXSetNumIndStages(1) ||
        !c.GXSetTevIndWarp(0, 0, true, false, 1) || c.stage(material, 0, 0, 0) ||
        !c.GXSetNumIndStages(0) || !c.GXSetTevDirect(0)) {
        return false;
    }
    const int16_t signedColor[4]{1, -1, 0, 0};
    if (!c.GXSetTevOp(0, 0) || !c.GXSetTevColorIn(0, 15, 8, 10, 15) ||
        !c.GXSetTevAlphaIn(0, 7, 4, 5, 7) || !c.GXSetTevColorOp(0, 0, 0, 0, true, 0) ||
        !c.GXSetTevAlphaOp(0, 0, 0, 0, true, 0) || !c.GXSetTevColorS10(0, signedColor) ||
        !c.GXSetTevKColor(1, {1, 2, 3, 4}) || !c.GXSetTevKColorSel(0, 12) ||
        !c.GXSetTevKAlphaSel(0, 28) || !c.GXSetTevSwapMode(0, 0, 0) ||
        !c.GXSetTevSwapModeTable(0, 0, 1, 2, 3) || !c.GXSetTevOrder(0, 0, 0, 4) ||
        !c.GXSetNumTevStages(1) || c.GXSetNumTevStages(7) || !c.stage(material, 0, 0, 0) ||
        material.combiner != 0x10001) {
        return false;
    }
    if (!c.GXSetTevColorOp(0, 0, 0, 0, false, 0) || c.stage(material, 0, 0, 0) ||
        !c.GXSetTevColorOp(0, 0, 0, 0, true, 0)) {
        return false;
    }
    // Only a vertex color can replace the raster input. Zero and null channels read a zero constant.
    for (unsigned channel = 0; channel < 256; ++channel) {
        const bool vertex = channel < 6, zero = channel == 6 || channel == 255;
        if (!c.GXSetTevOrder(0, 0, 0, uint8_t(channel)) || c.stage(material, 0, 0, 0) != (vertex || zero) ||
            (vertex && material.source != 0x00030003) ||
            (zero && (material.source != 0x0ee30ee3 || material.color))) {
            return false;
        }
    }
    // Without a vertex color the blend operation gives the texture, not white.
    if (!c.GXSetTevOp(0, 2) || !c.stage(material, 0, 0, 0) || material.source != 0x0ee30333 ||
        (material.combiner & 0xffff) || material.color) {
        return false;
    }
    // The scale of the stage applies to texture times constant plus the previous value.
    if (!c.GXSetTevColorIn(0, 15, 8, 14, 0) || !c.GXSetTevAlphaIn(0, 7, 7, 7, 0)) {
        return false;
    }
    for (unsigned scale = 0; scale < 4; ++scale) {
        if (!c.GXSetTevColorOp(0, 0, 0, uint8_t(scale), true, 0) ||
            c.stage(material, 0, 0, 0x123456) != (scale < 2) || material.color != 0x123456 ||
            material.scale != (scale ? 1u : 0u)) {
            return false;
        }
    }
    // One constant cannot hold a factor and a different addend.
    const int16_t addend[4]{0x56, 0x34, 0x12, 0x78}, other[4]{0x56, 0x34, 0x13, 0x78};
    if (!c.GXSetTevColorOp(0, 0, 0, 0, true, 0) || !c.GXSetTevColorIn(0, 15, 8, 14, 2) ||
        !c.GXSetTevAlphaIn(0, 7, 4, 6, 1) || !c.GXSetTevColorS10(1, addend) ||
        !c.stage(material, 0, 0, 0x78123456) || material.color != 0x78123456 ||
        c.stage(material, 0, 0, 0x79123456) || !c.GXSetTevColorS10(1, other) ||
        c.stage(material, 0, 0, 0x78123456)) {
        return false;
    }
    // Four previous inputs double that value. A stage without inputs is not a pass-through.
    if (!c.GXSetTevColorIn(0, 0, 0, 0, 0) || c.stage(material, 0, 0, 0) || !c.GXSetTevOp(0, 0) ||
        !c.GXSetTevAlphaIn(0, 0, 0, 0, 0) || c.stage(material, 0, 0, 0) || !c.GXSetTevOp(0, 0) ||
        !c.GXSetTevOrder(0, 0, 0, 4) || !c.stage(material, 0, 0, 0)) {
        return false;
    }
    c.GXSetAlphaCompare(4, 128, 0, 7, 0);
    c.GXSetBlendMode(1, 4, 5, 0);
    c.GXSetColorUpdate(true);
    c.GXSetAlphaUpdate(false);
    c.GXSetZMode(true, 3, true);
    c.GXSetZCompLoc(true);
    c.GXSetPixelFmt(1, 0);
    native::PixelState pixel{};
    if (c.raster(pixel) != AlphaRoute::Single) {
        return false;
    }
    if (pixel.depth & native::kWriteAlpha) {
        return false;
    }
    c.GXSetAlphaCompare(4, 10, 0, 1, 12);
    if (c.raster(pixel) != AlphaRoute::Single ||
        pixel.alphaTest != native::alphaWord(native::Compare::Equal, 11)) {
        return false;
    }
    c.GXSetAlphaCompare(4, 10, 0, 1, 13);
    if (c.raster(pixel) == AlphaRoute::Single) {
        return false;
    }
    uint32_t v[]{1, 2, 3};
    if (!c.GXBegin(geometry::Primitive::Triangles, 0, 3, v, sizeof v, 4)) {
        return false;
    }
    unsigned char buffer[32]{};
    auto& writer = c.GXBeginDisplayList(buffer, sizeof buffer);
    if (c.GXBegin(geometry::Primitive::Triangles, 0, 3, v, sizeof v, 4)) {
        return false;
    }
    if (!writer.begin(geometry::Primitive::Triangles, 3)) {
        return false;
    }
    auto* slot = writer.reserve(sizeof v);
    if (!slot) {
        return false;
    }
    memcpy(slot, v, sizeof v);
    const auto size = c.GXEndDisplayList();
    if (size != 32 || !c.GXCallDisplayList(buffer, size, 4) ||
        c.GXCallDisplayList(buffer, size - 1, 4) || !c.GXCopyDisp(true)) {
        return false;
    }
    if (!c.GXSetCullMode(3) || !c.GXCallDisplayList(buffer, size, 4) ||
        !c.GXBegin(geometry::Primitive::Triangles, 0, 3, v, sizeof v, 4)) {
        return false;
    }
    c.GXResetWriteGatherPipe();
    const auto counters = c.GXReadXfRasMetric();
    return counters.copies == 1 && counters.vertices == 6 && counters.indices == 6 &&
           counters.draws == 2 && !c.GXGetOverflowCount();
}
} // namespace citrogx::test
