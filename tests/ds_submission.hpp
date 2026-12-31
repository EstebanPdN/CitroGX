#pragma once
#include <citrogx/ds/raster.hpp>
#include <citrogx/ds/effects.hpp>
#include <citrogx/ds/uniforms.hpp>
#include <array>

inline bool checkDsUniforms() {
    using namespace citrogx;
    ds::Uniforms uniforms;
    if (uniforms.range(95, 2) || uniforms.range(0, 0) || uniforms.boolean(120, true) ||
        uniforms.integer(95, 0, 0, 0, 0) || uniforms.integer(96, 0, 256, 0, 0)) {
        return false;
    }
    auto* run = uniforms.range(31, 34);
    if (!run) {
        return false;
    }
    for (unsigned i = 0; i < 34; ++i) {
        run[i] = ds::vector(1, 2, 3, float(i));
    }
    if (!uniforms.boolean(119, true) || !uniforms.integer(99, 1, 2, 3, 4)) {
        return false;
    }
    std::array<u32, 145> buffer{};
    buffer.fill(42);
    Words shortList(buffer.data(), buffer.data() + 143);
    if (uniforms.emit(shortList) || shortList.size() || buffer[0] != 42) {
        return false;
    }
    Words out(buffer.data(), buffer.data() + 144);
    if (!uniforms.emit(out) || out.size() != 144 || buffer[0] != 0x8000001f || buffer[2] != 0 ||
        buffer[4] != bitsOf(3) || buffer[140] != 0x04030201 || buffer[141] != 0x000f02b4 ||
        buffer[142] != 0x7fff8000 || buffer[144] != 42) {
        return false;
    }
    if (!uniforms.emit(out) || out.size() != 144) {
        return false;
    }
    uniforms.set(0, 1, 2, 3, 4);
    uniforms.set(95, 2, 3, 4, 5);
    Words next(buffer.data(), buffer.data() + 16);
    return uniforms.emit(next) && next.size() == 16 && buffer[0] == 0x80000000 &&
           buffer[8] == 0x8000005f;
}

#ifdef __3DS__
#include <citrogx/ds/video.hpp>
inline bool checkDsVideo() {
    namespace video = citrogx::ds::video;
    if (video::start(12) || !video::start(64 * 1024)) {
        return false;
    }
    video::Sampler s{};
    bool ok = !video::start(64 * 1024) && !video::texture(&s, 7, 16, GPU_RGBA8) &&
              video::texture(&s, 16, 16, GPU_RGBA8, true) &&
              !video::texture(&s, 16, 16, GPU_RGBA8, true);
    auto* target = ok ? video::surface(&s, true) : nullptr;
    ok = ok && target && target->frameBuf.depthBuf && !video::clear(target, 0);
    if (video::begin(false)) {
        ok = ok && !video::begin(false) && video::clear(target, 0x102030ff) &&
             !video::clearRows(target, 0, 3, 8) && !video::clearRows(target, 0, 16, 8) &&
             video::clearRows(target, 0, 0, 8);
        ok = video::end() && ok;
    } else {
        ok = false;
    }
    if (target) {
        video::destroy(target);
    }
    video::release(&s);
    video::fini();
    return ok && !s.data && !video::begin(false);
}
#endif

inline bool checkDsRaster() {
    using namespace citrogx;
    namespace raster = citrogx::ds::raster;
    std::array<u32, 191> data{};
    data.fill(42);
    auto fb = raster::Frame{0x18000000, 0, 240, 400, raster::Color::Rgb8};
    constexpr raster::Area box{0, 0, 240, 400};
    Words small(data.data(), data.data() + 29);
    if (raster::target(small, fb, box, false) || small.size() || data[0] != 42) {
        return false;
    }
    Words w(data.data(), data.data() + 190);
    fb.depth = 3;
    if (raster::target(w, fb, box, true) || w.size()) {
        return false;
    }
    fb.depth = 0;
    if (raster::target(w, fb, {0, 1, 240, 400}, true) || !raster::target(w, fb, box, false) ||
        w.size() != 30 || data[4] != fb.color / 8 || data[5] != (0x01000000u | (399u << 12) | 240u)) {
        return false;
    }
    if (raster::scissor(w, 3, 1, 2, 1, 6) || !raster::scissor(w, 3, 1, 2, 7, 6) ||
        data[32] != 0x20001 || data[33] != 0x50006) {
        return false;
    }
    if (raster::sampler(w, 3, 8, 8, 8, 0, 0) || raster::sampler(w, 1, 8, 9, 8, 0, 0) ||
        !raster::sampler(w, 1, 8, 8, 8, 0, 0) || raster::attributes(w, 6) ||
        !raster::attributes(w, 5) || w.size() != 54) {
        return false;
    }
    float table[256]{};
    table[0] = 1;
    table[128] = -0.5f;
    if (!raster::fogTable(w, table, 0x101010) || w.size() != 188 ||
        data[58] != ((2047u << 13) | 7168u)) {
        return false;
    }
    return raster::scissor(w, 0, 0, 0, 0, 0) && w.size() == 190 && data[190] == 42;
}

inline bool checkDsEffects() {
    using namespace citrogx::ds::effects;
    State state{};
    Deltas batch;
    batch.buffer0(0x1200, 0x210, 0x30180000);
    cull(state, 2, &batch);
    depth_test(state, true, 6, 31, &batch);
    stencil(state, true, 2, 1, 255, 1, 0, 2, 0, &batch);
    alpha_test(state, true, 6, 42, &batch);
    alpha_blend(state, 0, 0, 6, 7, 1, 0, &batch);
    if (!batch.valid() || batch.count != 20 || state.depthTest != 0x1f61 ||
        state.stencilMode != 0xff010121 || state.stencilOp != 0x20 || state.alphaTest != 0x2a61 ||
        state.alphaBlend != 0x01760000 || state.fragOpMode != 0x100 || batch.words[5] != 0x000f0040 ||
        batch.words[9] != 0x00080126 || batch.words[19] != 0x00070100) {
        return false;
    }
    alpha_blend(state, 0, 0, 1, 0, 1, 0, &batch);
    if (batch.count != 22 || !batch.valid()) {
        return false;
    }
    batch.buffer0(0, 0, 0);
    if (batch.valid() || batch.count != 22) {
        return false;
    }
    batch.reset();
    for (unsigned i = 0; i < 13; ++i) {
        batch.write(reg_alpha_test, 0);
    }
    return !batch.valid() && batch.count == 24;
}
