// Source-level GX entry points for native ports. These names do not imply
// binary compatibility. No guest addresses, FIFO instructions or hidden queue.
#pragma once
#include <citrogx/gx/state.hpp>
#include <citrogx/gx/alpha.hpp>
#include <citrogx/gx/geometry.hpp>
#include <citrogx/gx/texture.hpp>
#include <citrogx/gx/raster.hpp>
#include <array>

namespace citrogx::gx {
using Rgba = std::array<uint8_t, 4>;
struct Progress {
    bool busy;
    unsigned rejected;
    uint16_t completed;
};
struct Metrics {
    unsigned draws, vertices, indices, copies;
};

// Backend calls are typed C++ calls. The backend owns buffers, upload
// lifetimes, fences and presentation. Inspect the state at submission time.
template <class Backend> class Context {
    using Byte = uint8_t;
    Backend& backend;
    state::State s{};
    Metrics metrics{};
    geometry::BlockWriter writer;
    bool recording{}, measure{};
    unsigned overflow{};
    static void color(Byte (&to)[4], Rgba c) { memcpy(to, c.data(), 4); }
    static constexpr bool isSurface(geometry::Primitive p) {
        using P = geometry::Primitive;
        return p == P::Triangles || p == P::TriangleStrip || p == P::TriangleFan || p == P::Quads;
    }
    static constexpr bool validStage(unsigned i) { return i < 16; }

public:
    explicit Context(Backend& b) : backend(b) { GXInit(); }
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    const state::State& snapshot() const { return s; }
    void GXInit() {
        s = {};
        metrics = {};
        writer = {};
        recording = measure = false;
        overflow = 0;
        GXClearVtxDesc();
        s.color_update = s.z_enable = s.z_update = 1;
        s.cmp0 = s.cmp1 = 7;
        s.z_func = 3;
        s.num_stages = 1;
        state::filter(s, nullptr);
        for (unsigned i = 0; i < 16; ++i) {
            state::direct(s.tev[i]);
            state::order(s.tev[i], 255, 255, 255);
        }
        for (auto& map : s.swap) {
            for (unsigned i = 0; i < 4; ++i) {
                map[i] = Byte(i);
            }
        }
        GXSetTevOp(0, 4);
        GXSetTevOrder(0, 255, 255, 0);
    }
    Progress GXGetGPStatus() const { return {backend.busy(), overflow, GXReadDrawSync()}; }
    unsigned GXGetOverflowCount() const { return overflow; }
    // Miscellaneous FIFO tuning has no equivalent in the native writer.
    static constexpr bool GXSetMisc(unsigned, unsigned) { return false; }
    void GXResetWriteGatherPipe() {
        writer = {};
        recording = false;
    }
    void GXSetDrawSync(unsigned id) {
        state::token(s, id);
        backend.fence(s.draw_token);
    }
    uint16_t GXReadDrawSync() const { return backend.completed(); }
    void GXDrawDone() { backend.wait(); }
    void GXSetGPMetric(bool enabled) { measure = enabled; }
    void GXClearGPMetric() { metrics = {}; }
    Metrics GXReadXfRasMetric() const { return metrics; }
    static constexpr bool GXSetDither(bool enabled) { return !enabled; }

    bool GXSetVtxDesc(unsigned slot, unsigned kind) {
        slot = state::attribute(slot);
        if (slot >= state::AttributeSlots || kind > 3) {
            return false;
        }
        s.vcd[slot] = Byte(kind);
        return true;
    }
    void GXClearVtxDesc() {
        memset(s.vcd, 0, sizeof s.vcd);
        s.vcd[9] = 1;
    }
    bool GXSetVtxAttrFmt(unsigned fmt, unsigned slot, Byte count, Byte type, Byte fraction) {
        slot = state::attribute(slot);
        if (fmt >= 8 || slot >= state::AttributeSlots || fraction > 31) {
            return false;
        }
        s.vat[fmt][slot] = state::vertexFormat(count, type, fraction);
        return true;
    }
    bool GXSetArray(unsigned slot, unsigned handle, Byte stride) {
        slot = state::attribute(slot);
        if (slot >= state::AttributeSlots) {
            return false;
        }
        s.array_base[slot] = handle;
        s.array_stride[slot] = stride;
        return true;
    }
    void GXInvalidateVtxCache() { backend.invalidateVertices(); }
    bool GXBegin(geometry::Primitive primitive, unsigned fmt, unsigned vertices, const void* records,
                 size_t bytes, size_t stride) {
        const auto count = geometry::indexCount(primitive, vertices);
        if (recording || !records || !stride || !count || fmt >= 8 || vertices > bytes / stride) {
            return false;
        }
        if (s.cull == 3 && isSurface(primitive)) {
            return true;
        }
        if (!backend.draw(s, primitive, fmt, records, vertices, stride)) {
            ++overflow;
            return false;
        }
        if (measure) {
            ++metrics.draws;
            metrics.vertices += vertices;
            metrics.indices += count;
        }
        return true;
    }
    bool GXSetTexCoordGen2(unsigned dest, Byte fn, Byte src, unsigned matrix, bool normalize,
                           unsigned post) {
        if (dest >= 8) {
            return false;
        }
        s.texgen[dest] = state::generator(fn, src, matrix, normalize, post);
        return true;
    }
    bool GXSetNumTexGens(unsigned n) {
        if (n > 8) {
            return false;
        }
        s.num_texgens = Byte(n);
        return true;
    }
    bool GXLoadPosMtxImm(const float (&m)[12], unsigned slot) {
        return state::loadRows(s.xf, slot, m, 3);
    }
    bool GXLoadNrmMtxImm(const float (&m)[12], unsigned slot) {
        float n[9];
        xf::normalMatrix(n, m);
        return state::loadRows(s.nrm, slot, n, 3, 3);
    }
    bool GXSetCurrentMtx(unsigned slot) {
        if (slot > 61) {
            return false;
        }
        s.cur_pos = slot;
        return true;
    }
    bool GXLoadTexMtxImm(const float* m, size_t floats, unsigned id, bool shortMatrix) {
        const unsigned rows = shortMatrix ? 2 : 3;
        if (id >= 128 || floats < 4 * rows) {
            return false;
        }
        return state::loadRows(id >= 64 ? s.post : s.xf, id & 63, m, rows);
    }
    void GXSetProjection(const float (&m)[16], bool ortho) {
        xf::projection(s.proj, m, ortho);
        s.proj_type = ortho;
    }
    void GXSetViewport(float x, float y, float w, float h, float n, float f) {
        state::viewport(s, x, y, w, h, n, f);
    }
    void GXSetViewportJitter(float x, float y, float w, float h, float n, float f, unsigned field) {
        GXSetViewport(x, xf::jitter(y, field), w, h, n, f);
    }
    void GXSetScissor(unsigned x, unsigned y, unsigned w, unsigned h) { state::scissor(s, x, y, w, h); }
    bool GXSetCullMode(unsigned mode) {
        if (mode > 3) {
            return false;
        }
        s.cull = Byte(mode);
        return true;
    }
    static bool GXAdjustForOverscan(xf::Display& d, unsigned x, unsigned y, unsigned tv,
                                    unsigned mode) {
        return xf::overscan(d, x, y, tv, mode);
    }
    void GXSetDispCopySrc(uint16_t x, uint16_t y, uint16_t w, uint16_t h) {
        state::copySource(s, x, y, w, h);
    }
    void GXSetDispCopyDst(uint16_t w, uint16_t h) { state::copyDestination(s, w, h); }
    unsigned GXSetDispCopyYScale(float factor) {
        const auto scale = xf::copyScale(s.copy_src[3], factor);
        s.copy_y_scale = scale.scale;
        s.xfb_height = uint16_t(scale.lines);
        return scale.lines;
    }
    void GXSetCopyClear(Rgba c, unsigned depth) {
        color(s.clear_color, c);
        s.clear_z = depth & 0xffffff;
    }
    void GXSetCopyFilter(const Byte (&taps)[7]) { state::filter(s, taps); }
    void GXSetCopyFilter(std::nullptr_t) { state::filter(s, nullptr); }
    void GXSetDispCopyGamma(Byte gamma) { s.gamma = gamma; }
    bool GXCopyDisp(bool clear) {
        if (!backend.present(s, clear)) {
            ++overflow;
            return false;
        }
        if (measure) {
            ++metrics.copies;
        }
        return true;
    }

    static void GXInitLightAttnK(state::LightObj& light, float x, float y, float z) {
        light.k0 = x;
        light.k1 = y;
        light.k2 = z;
    }
    static void GXInitLightSpot(state::LightObj& light, float degrees, unsigned fn) {
        auto k = xf::spot(degrees, fn);
        light.a0 = k.a0;
        light.a1 = k.a1;
        light.a2 = k.a2;
    }
    static void GXInitLightPos(state::LightObj& light, float x, float y, float z) {
        light.px = x;
        light.py = y;
        light.pz = z;
    }
    static void GXInitLightDir(state::LightObj& light, float x, float y, float z) {
        const auto n = xf::direction(x, y, z);
        light.nx = n.x;
        light.ny = n.y;
        light.nz = n.z;
    }
    static void GXInitSpecularDir(state::LightObj& light, float x, float y, float z) {
        const auto spec = xf::specular(x, y, z);
        GXInitLightPos(light, spec.position.x, spec.position.y, spec.position.z);
        light.nx = spec.normal.x;
        light.ny = spec.normal.y;
        light.nz = spec.normal.z;
    }
    static void GXInitLightColor(state::LightObj& light, Rgba c) { color(light.color, c); }
    bool GXLoadLightObjImm(const state::LightObj& light, unsigned mask) {
        const auto i = xf::firstLight(mask);
        if (i >= 8 || (mask & (mask - 1))) {
            return false;
        }
        s.lights[i] = light;
        return true;
    }
    bool GXSetChanAmbColor(unsigned slot, Rgba c) {
        if (slot >= 6) {
            return false;
        }
        xf::channel(s.amb, slot, {c[0], c[1], c[2], c[3]});
        return true;
    }
    bool GXSetChanMatColor(unsigned slot, Rgba c) {
        if (slot >= 6) {
            return false;
        }
        xf::channel(s.mat, slot, {c[0], c[1], c[2], c[3]});
        return true;
    }
    bool GXSetNumChans(unsigned n) {
        if (n > 2) {
            return false;
        }
        s.num_chans = Byte(n);
        return true;
    }
    bool GXSetChanCtrl(unsigned i, bool enable, bool ambient, bool material, Byte mask, Byte diffuse,
                       Byte attn) {
        return state::setChannel(s.chan, i,
                                 state::channel(enable, ambient, material, mask, diffuse, attn));
    }

    static unsigned GXGetTexBufferSize(unsigned w, unsigned h, unsigned fmt, bool mip,
                                       unsigned levels) {
        return texture::mipBytes(w, h, fmt, mip ? levels : 1);
    }
    static bool GXInitTexObj(state::GTexObj& o, unsigned image, unsigned w, unsigned h, unsigned fmt,
                             Byte wrapS, Byte wrapT, bool mip) {
        if (!texture::levelBytes(w, h, fmt)) {
            return false;
        }
        auto a = texture::sampler(w, h, fmt, wrapS, wrapT, mip);
        o = {a.wrapS,
             a.wrapT,
             a.minFilter,
             a.magFilter,
             a.minLod16,
             a.maxLod16,
             a.anisotropy,
             a.mip,
             uint16_t(w),
             uint16_t(h),
             image,
             0,
             fmt,
             0,
             0,
             0};
        return true;
    }
    static bool GXInitTexObjCI(state::GTexObj& o, unsigned image, unsigned w, unsigned h, unsigned fmt,
                               Byte wrapS, Byte wrapT, bool mip, unsigned palette) {
        if (fmt < texture::CI4 || fmt > texture::CI14X2 || palette >= 20 ||
            !GXInitTexObj(o, image, w, h, fmt, wrapS, wrapT, mip)) {
            return false;
        }
        o.tlut = palette;
        return true;
    }
    static void GXInitTexObjLOD(state::GTexObj& o, Byte min, Byte mag, float low, float high,
                                float bias, Byte aniso) {
        texture::Sampler a{};
        texture::setLod(a, min, mag, low, high, bias, aniso);
        o.min_filter = a.minFilter;
        o.mag_filter = a.magFilter;
        o.min_lod16 = a.minLod16;
        o.max_lod16 = a.maxLod16;
        o.bias32 = a.bias32;
        o.aniso = a.anisotropy;
    }
    bool GXLoadTexObj(const state::GTexObj& o, unsigned slot) {
        if (slot >= 8 || !texture::levelBytes(o.width, o.height, o.format)) {
            return false;
        }
        s.map[slot] = o;
        s.map_valid[slot] = 1;
        return true;
    }
    static bool GXInitTlutObj(state::GTlutObj& o, unsigned handle, Byte fmt, unsigned count) {
        if (!count || count > 16384 || fmt > texture::Palette5A3) {
            return false;
        }
        o = {handle, uint16_t(count), fmt, 0, 0};
        return true;
    }
    bool GXLoadTlut(const state::GTlutObj& o, unsigned slot) {
        if (slot >= 20 || !o.count || o.count > 16384 || o.format > texture::Palette5A3 ||
            !backend.palette(o, slot)) {
            return false;
        }
        ++s.tex_epoch;
        return true;
    }
    void GXInvalidateTexAll() { ++s.tex_epoch; }

    bool GXSetIndTexMtx(unsigned slot, const float (&m)[6], int8_t exponent) {
        if (!slot || slot > 3) {
            return false;
        }
        memcpy(s.ind_mtx[slot - 1], m, sizeof m);
        s.ind_exp[slot - 1] = exponent;
        return true;
    }
    bool GXSetIndTexCoordScale(unsigned i, Byte u, Byte v) {
        if (i >= 4) {
            return false;
        }
        s.ind[i].scale_s = u;
        s.ind[i].scale_t = v;
        return true;
    }
    bool GXSetIndTexOrder(unsigned i, Byte coord, Byte map) {
        if (i >= 4) {
            return false;
        }
        s.ind[i].coord = coord;
        s.ind[i].map = map;
        return true;
    }
    bool GXSetNumIndStages(unsigned n) {
        if (n > 4) {
            return false;
        }
        s.num_ind = Byte(n);
        return true;
    }
    bool GXSetTevDirect(unsigned i) {
        if (!validStage(i)) {
            return false;
        }
        state::direct(s.tev[i]);
        return true;
    }
    bool GXSetTevIndWarp(unsigned i, Byte stage, bool sign, bool replace, Byte mtx) {
        if (!validStage(i) || stage >= 4) {
            return false;
        }
        state::warp(s.tev[i], stage, sign, replace, mtx);
        return true;
    }

    bool GXSetTevOp(unsigned i, unsigned mode) {
        if (!validStage(i) || mode > 4) {
            return false;
        }
        const Byte colorIn = i ? 0 : 10, alphaIn = i ? 0 : 5;
        constexpr Byte kZero = 15, aZero = 7;
        switch (mode) {
        case 0:
            GXSetTevColorIn(i, kZero, 8, colorIn, kZero);
            GXSetTevAlphaIn(i, aZero, 4, alphaIn, aZero);
            break;
        case 1:
            GXSetTevColorIn(i, colorIn, 8, 9, kZero);
            GXSetTevAlphaIn(i, aZero, aZero, aZero, alphaIn);
            break;
        case 2:
            GXSetTevColorIn(i, colorIn, 12, 8, kZero);
            GXSetTevAlphaIn(i, aZero, 4, alphaIn, aZero);
            break;
        case 3:
            GXSetTevColorIn(i, kZero, kZero, kZero, 8);
            GXSetTevAlphaIn(i, aZero, aZero, aZero, 4);
            break;
        default:
            GXSetTevColorIn(i, kZero, kZero, kZero, colorIn);
            GXSetTevAlphaIn(i, aZero, aZero, aZero, alphaIn);
        }
        GXSetTevColorOp(i, 0, 0, 0, true, 0);
        GXSetTevAlphaOp(i, 0, 0, 0, true, 0);
        return true;
    }
    bool GXSetTevColorIn(unsigned i, Byte a, Byte b, Byte c, Byte d) {
        if (!validStage(i) || (a | b | c | d) > 15) {
            return false;
        }
        auto& t = s.tev[i];
        t.ca = a;
        t.cb = b;
        t.cc = c;
        t.cd = d;
        t.material = state::preset(t);
        return true;
    }
    bool GXSetTevAlphaIn(unsigned i, Byte a, Byte b, Byte c, Byte d) {
        if (!validStage(i) || (a | b | c | d) > 7) {
            return false;
        }
        auto& t = s.tev[i];
        t.aa = a;
        t.ab = b;
        t.ac = c;
        t.ad = d;
        t.material = state::preset(t);
        return true;
    }
    bool GXSetTevColorOp(unsigned i, Byte op, Byte bias, Byte scale, bool clamp, Byte out) {
        if (!validStage(i) || op > 15 || (bias | scale | out) > 3) {
            return false;
        }
        auto& t = s.tev[i];
        t.cop = op;
        t.cbias = bias;
        t.cscale = scale;
        t.cclamp = clamp;
        t.cout = out;
        return true;
    }
    bool GXSetTevAlphaOp(unsigned i, Byte op, Byte bias, Byte scale, bool clamp, Byte out) {
        if (!validStage(i) || op > 15 || (bias | scale | out) > 3) {
            return false;
        }
        auto& t = s.tev[i];
        t.aop = op;
        t.abias = bias;
        t.ascale = scale;
        t.aclamp = clamp;
        t.aout = out;
        return true;
    }
    bool GXSetTevColorS10(unsigned slot, const int16_t (&rgba)[4]) {
        if (slot >= 4) {
            return false;
        }
        memcpy(s.reg[slot], rgba, sizeof rgba);
        return true;
    }
    bool GXSetTevKColor(unsigned slot, Rgba value) {
        if (slot >= 4) {
            return false;
        }
        color(s.konst[slot], value);
        return true;
    }
    bool GXSetTevKColorSel(unsigned i, Byte sel) {
        if (!validStage(i)) {
            return false;
        }
        s.tev[i].ksel_c = sel;
        return true;
    }
    bool GXSetTevKAlphaSel(unsigned i, Byte sel) {
        if (!validStage(i)) {
            return false;
        }
        s.tev[i].ksel_a = sel;
        return true;
    }
    bool GXSetTevSwapMode(unsigned i, Byte raster, Byte tex) {
        if (!validStage(i) || raster >= 4 || tex >= 4) {
            return false;
        }
        s.tev[i].ras_swap = raster;
        s.tev[i].tex_swap = tex;
        return true;
    }
    bool GXSetTevSwapModeTable(unsigned id, Byte r, Byte g, Byte b, Byte a) {
        if (id >= 4 || (r | g | b | a) > 3) {
            return false;
        }
        color(s.swap[id], {r, g, b, a});
        return true;
    }
    void GXSetAlphaCompare(Byte a, Byte refA, Byte combine, Byte b, Byte refB) {
        s.cmp0 = a & 7;
        s.ref0 = refA;
        s.cmp_op = combine & 3;
        s.cmp1 = b & 7;
        s.ref1 = refB;
    }
    bool GXSetTevOrder(unsigned i, Byte coord, unsigned map, Byte chan) {
        if (!validStage(i)) {
            return false;
        }
        state::order(s.tev[i], coord, map, chan);
        return true;
    }
    bool GXSetNumTevStages(unsigned n) {
        if (!n || n > 6) {
            return false;
        }
        s.num_stages = Byte(n);
        return true;
    }
    void GXSetBlendMode(Byte mode, Byte source, Byte dest, Byte logic) {
        s.blend_type = mode;
        s.blend_src = source;
        s.blend_dst = dest;
        s.logic_op = logic;
    }
    void GXSetColorUpdate(bool enable) { s.color_update = enable; }
    void GXSetAlphaUpdate(bool enable) { s.alpha_update = enable; }
    void GXSetZMode(bool enable, Byte test, bool update) {
        s.z_enable = enable;
        s.z_func = test & 7;
        s.z_update = update;
    }
    void GXSetZCompLoc(bool early) { s.z_before_tex = early; }
    void GXSetPixelFmt(Byte pixel, Byte depth) {
        s.pixel_fmt = pixel;
        s.z_fmt = depth;
    }

    // This is a native geometry block. Enclosed state changes do not form a
    // program. Begin each primitive and reserve its vertex data on the writer.
    geometry::BlockWriter& GXBeginDisplayList(void* memory, size_t capacity) {
        writer.reset(memory, capacity);
        recording = true;
        return writer;
    }
    size_t GXEndDisplayList() {
        if (!recording) {
            return 0;
        }
        recording = false;
        const auto bytes = writer.finish();
        if (!bytes) {
            ++overflow;
        }
        return bytes;
    }
    bool GXCallDisplayList(const void* data, size_t bytes, size_t stride) {
        if (recording) {
            return false;
        }
        const auto block = geometry::Block::open(data, bytes, stride);
        if (!block) {
            return false;
        }
        if (s.cull == 3) {
            return true; // Blocks contain triangles or triangle strips.
        }
        if (!backend.block(s, block, data, stride)) {
            ++overflow;
            return false;
        }
        if (measure) {
            ++metrics.draws;
            metrics.vertices += block.vertices();
            metrics.indices += block.indices();
        }
        return true;
    }

    // Resolve supported expressions only. The caller supplies the resolved
    // literal and texture unit, including unit 3 for an absent texture.
    bool stage(MaterialStage& out, unsigned i, unsigned unit, uint32_t literal) const {
        if (i >= s.num_stages || i >= 6 || s.num_ind) {
            return false;
        }
        const auto& t = s.tev[i];
        const Color rgb = colorId(t.material);
        const Alpha opacity = alphaId(t.material);
        const bool scales = rgb == Color::DoubleTextureScaleAdd;
        if (!t.cclamp || !t.aclamp || t.cop || t.cbias || t.cscale > unsigned(scales) || t.cout || t.aop ||
            t.abias || t.ascale || t.aout || t.tex_swap || t.ras_swap || t.ind_stage != 255) {
            return false;
        }
        // Four previous inputs give twice that value in GX. The preset is for a stage without inputs.
        if (rgb == Color::Initial || opacity == Alpha::Initial) {
            return false;
        }
        // One constant is both factor and addend, so register 0 must hold the same value.
        for (unsigned k = 0; k < 4; ++k) {
            if ((k < 3 ? rgb == Color::TextureScaleBias : opacity == Alpha::TextureScaleBias) &&
                s.reg[1][k] != int((literal >> 8 * k) & 255)) {
                return false;
            }
        }
        // Channels 0 to 5 are the vertex colors. GX_COLOR_ZERO and GX_COLOR_NULL give zero.
        if (t.chan == 7 || t.chan == 8 || (t.chan > 8 && t.chan != 255)) {
            return false; // The bump channels come from an indirect texture.
        }
        for (unsigned k = 0; k < 4; ++k) {
            if (s.swap[0][k] != k) {
                return false;
            }
        }
        if (!materialStage(out, t.material, unit, t.chan < 6, literal)) {
            return false;
        }
        if (scales) {
            out.scale = (out.scale & ~3u) | t.cscale;
        }
        return true;
    }
    AlphaRoute raster(native::PixelState& out) const {
        const auto route =
            bindRaster(out, {s.cull, s.blend_type, s.blend_src, s.blend_dst, s.logic_op, s.color_update,
                             s.alpha_update, s.z_enable, s.z_func, s.z_update, s.pixel_fmt, s.cmp0,
                             s.ref0, s.cmp_op, s.cmp1, s.ref1});
        if (!s.alpha_update) {
            out.depth &= ~native::kWriteAlpha;
        }
        if (route != AlphaRoute::Single &&
            exactAlpha(out.alphaTest, s.cmp0, s.ref0, s.cmp_op, s.cmp1, s.ref1)) {
            return AlphaRoute::Single;
        }
        return route;
    }
};
} // namespace citrogx::gx
