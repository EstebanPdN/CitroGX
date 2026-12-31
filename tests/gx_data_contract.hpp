#pragma once
#include <citrogx/gx/state.hpp>
#include <citrogx/gx/texture.hpp>
#include <citrogx/gx/tiles.hpp>
#include <array>
#include <type_traits>

namespace citrogx::test {
inline bool gxTransformContract() {
    using namespace gx;
    static_assert(std::is_trivially_copyable_v<state::State>);
    static_assert(state::attribute(25) == 10 && state::attribute(13) == 13);
    static_assert(state::vertexFormat(0, 3, 33).frac == 1);
    static_assert(state::generator(2, 3, 15, true, 64).normalize == 1);
    static_assert(state::channel(true, false, false, 1, 2, 0).diff == 0);
    static_assert(xf::firstLight(0x60) == 5 && xf::firstLight(0x100) == 8);
    static_assert(xf::jitter(1.f, 0) == .5f && xf::jitter(1.f, 1) == 1.f);
    static_assert(xf::copyScale(528, 1.f).lines == 528);
    static_assert(xf::copyScale(0, 0.f).lines == 1);
    state::State s{};
    const float m[]{1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    if (!state::loadRows(s.xf, 61, m, 3) || s.xf[255] != 12) {
        return false;
    }
    if (state::loadRows(s.xf, 62, m, 3) || s.xf[255] != 12) {
        return false;
    }
    float n[9];
    xf::normalMatrix(n, m);
    if (n[3] != 5 || n[8] != 11) {
        return false;
    }
    xf::projection(s.proj, m, true);
    if (s.proj[1] != 4 || s.proj[3] != 8) {
        return false;
    }
    xf::projection(s.proj, m, false);
    if (s.proj[1] != 3 || s.proj[3] != 7) {
        return false;
    }
    if (xf::spot(0.f, 2).a0 != 1 || xf::spot(90.f, 1).a1 != 1000) {
        return false;
    }
    if (xf::direction(1, 2, 3).z != -3 || xf::specular(0, 0, 1).normal.z != 0) {
        return false;
    }
    const uint8_t color[]{1, 2, 3, 4};
    xf::channel(s.amb, 1, color);
    if (s.amb[1][2] != 3 || s.amb[1][3] != 0) {
        return false;
    }
    xf::channel(s.amb, 3, color);
    if (s.amb[1][3] != 4 || s.amb[0][0]) {
        return false;
    }
    if (!state::setChannel(s.chan, 5, state::channel(1, 0, 0, 3, 1, 1)) || s.chan[1].mask != 3 ||
        s.chan[3].mask != 3 || s.chan[0].mask) {
        return false;
    }
    state::token(s, 0x12345);
    state::copySource(s, 4, 6, 640, 528);
    state::copyDestination(s, 400, 240);
    state::clear(s, color, 0x1ffffff);
    state::filter(s, nullptr);
    state::scissor(s, 1, 2, 3, 4);
    state::viewport(s, 1, 2, 3, 4, 0, 1);
    if (s.vfilter[3] != 22 || s.clear_z != 0xffffff || s.clear_color[2] != 3 || s.scissor[0] != 1 ||
        s.vp[3] != 4 || state::token(s) != 0x2345 || s.copy_src[2] != 640 || s.copy_dst[0] != 400) {
        return false;
    }
    state::order(s.tev[0], 2, 0x103, 0);
    if (s.tev[0].map != 255) {
        return false;
    }
    state::warp(s.tev[0], 3, true, true, 1);
    if (s.tev[0].ind_bias != 7 || s.tev[0].ind_wrap_t != 6) {
        return false;
    }
    state::direct(s.tev[0]);
    if (s.tev[0].ind_stage != 255 || s.tev[0].ind_bias) {
        return false;
    }
    xf::Display d{640, 528, 528, 0, 0, 640, 528};
    if (xf::overscan(d, 320, 8, 0, 1) || d.left != 0) {
        return false;
    }
    return xf::overscan(d, 8, 10, 0, 1) && d.width == 624 && d.lines == 508 && d.top == 10;
}

inline bool gxTextureContract() {
    using namespace gx::texture;
    static_assert(levelBytes(9, 9, I4) == 128 && levelBytes(3, 5, RGBA8) == 128);
    static_assert(mipBytes(8, 8, CMPR, 255) == 128);
    static_assert(!levelBytes(0, 2, I4) && !levelBytes(8, 8, 11));
    auto sm = sampler(64, 32, CI8, 1, 2, true);
    if (sm.minFilter != 3 || sm.maxLod16 != 96 || sm.wrapT != 2) {
        return false;
    }
    setLod(sm, 5, 1, -1, 12, -9, 6);
    if (sm.minLod16 || sm.maxLod16 != 160 || sm.bias32 != -128 || sm.anisotropy != 2) {
        return false;
    }
    std::array<uint8_t, 128> src{};
    std::array<uint8_t, 9 * 8 * 4 + 4> dst{};
    uint16_t lut[16]{0xffff, 0xf800, 0x07e0};
    auto read = [&](unsigned f, unsigned w = 1, unsigned h = 1) {
        return decode(src.data(), src.size(), w, h, f, {lut, 16, Palette565}, dst.data(), dst.size());
    };
    dst.fill(0x56);
    if (decode(src.data(), 31, 1, 1, I8, {}, dst.data(), 4) ||
        decode(src.data(), 32, 1, 1, I8, {}, dst.data(), 3) || dst[0] != 0x56) {
        return false;
    }
    src[0] = 0x12;
    src[1] = 0x34;
    src[32] = 0x56;
    src[33] = 0x78;
    if (!read(I4, 2) || dst[0] != 17 || dst[7] != 34) {
        return false;
    }
    if (!read(I8) || dst[3] != 0x12) {
        return false;
    }
    if (!read(IA4) || dst[0] != 34 || dst[3] != 17) {
        return false;
    }
    if (!read(IA8) || dst[0] != 0x34 || dst[3] != 0x12) {
        return false;
    }
    if (!read(RGBA8) || dst[0] != 0x34 || dst[1] != 0x56 || dst[2] != 0x78 || dst[3] != 0x12) {
        return false;
    }
    if (!read(CI4, 9, 8) || dst[0] != 255 || dst[1] != 0 || dst[5] != 255 || dst[9 * 8 * 4] != 0x56) {
        return false;
    }
    src[0] = 2;
    if (!read(CI8) || dst[1] != 255) {
        return false;
    }
    src[0] = 0xc0;
    src[1] = 1;
    if (!read(CI14X2) || dst[0] != 255 || dst[1]) {
        return false;
    }
    src[0] = 0xf8;
    src[1] = 0;
    if (!read(RGB565) || dst[0] != 255 || dst[1] || dst[2] || dst[3] != 255) {
        return false;
    }
    src[4] = 0x1b;
    if (!read(CMPR, 4) || dst[0] != 255 || dst[4] || dst[8] != 159 || dst[12] != 95) {
        return false;
    }
    src[0] = 0;
    src[1] = 0;
    if (!read(CMPR, 4) || dst[15]) {
        return false;
    }
    if (!read(RGB5A3) || dst[3]) {
        return false;
    }
    src[0] = 0x7f;
    src[1] = 0x08;
    if (!read(RGB5A3) || dst[0] != 255 || dst[1] || dst[2] != 136 || dst[3] != 255) {
        return false;
    }
    return paletteColor(0x80ff, PaletteIA8).a == 128;
}

inline bool gxTilesContract() {
    using F = native::PixelFormat;
    const uint8_t rgba[]{255, 128, 0, 255, 0, 0, 0, 0};
    std::array<uint32_t, 64> wide{};
    std::array<uint16_t, 64> half{};
    std::array<uint8_t, 64> small{};
    using gx::texture::pack;
    if (pack<F::RGBA8>(wide.data(), 255, rgba, 8, 2, 1, 8, 8)) {
        return false;
    }
    if (pack<F::RGBA8>(wide.data(), 256, rgba, 7, 2, 1, 8, 8)) {
        return false;
    }
    if (!pack<F::RGBA8>(wide.data(), 256, rgba, 8, 2, 1, 8, 8) || wide[42] != 0xff8000ff || wide[0] ||
        wide[43]) {
        return false;
    }
    if (!pack<F::RGBA4>(half.data(), 128, rgba, 8, 2, 1, 8, 8) || half[42] != 0xf80f) {
        return false;
    }
    if (!pack<F::RGB565>(half.data(), 128, rgba, 8, 2, 1, 8, 8) || half[42] != 0xfc00) {
        return false;
    }
    if (!pack<F::RGBA5551>(half.data(), 128, rgba, 8, 2, 1, 8, 8) || half[42] != 0xfc01) {
        return false;
    }
    if (!pack<F::LA8>(half.data(), 128, rgba, 8, 2, 1, 8, 8) || half[42] != 65535) {
        return false;
    }
    // A side that the shift would remove keeps one texel.
    std::array<uint8_t, 4 * 16> thin;
    thin.fill(255);
    std::array<uint32_t, 64> narrow{};
    if (!pack<F::RGBA8>(narrow.data(), 256, thin.data(), 64, 1, 16, 8, 8, 1)) {
        return false;
    }
    for (unsigned y = 0; y < 8; ++y) {
        // The column x = 0 in the order of the tile.
        if (narrow[(y & 1) << 1 | (y & 2) << 2 | (y & 4) << 3] != 0xffffffff) {
            return false;
        }
    }
    return pack<F::LA4>(small.data(), 64, rgba, 8, 2, 1, 8, 8) && small[42] == 255;
}
} // namespace citrogx::test
