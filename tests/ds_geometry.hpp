#pragma once
#include <citrogx/ds/geometry.hpp>

// Synthetic register fields, matrices and coefficients. All inputs are
// generated here so the checks can run on a 3DS without a game or files.
inline bool checkDsGeometry() {
    namespace ds = citrogx::ds;
    constexpr ds::Polygon translucent{(43u << 24) | (15u << 16) | 0xc8aau};
    static_assert(translucent.lights() == 10 && translucent.mode() == ds::PolygonMode::Toon);
    static_assert(translucent.faces() == ds::Faces::Front && translucent.alpha8() == 123);
    static_assert(translucent.fog() && translucent.equalDepth() && translucent.id() == 43);
    static_assert(translucent.depthWrite(true));
    constexpr ds::Polygon opaque{(31u << 16) | 0xc0u};
    static_assert(opaque.faces() == ds::Faces::Both && opaque.alpha8() == 255);
    static_assert(opaque.depthWrite(false) && !opaque.depthWrite(true));
    static_assert(!ds::Polygon{15u << 16}.depthWrite(false));
    static_assert(ds::Polygon{0xc0}.depthWrite(false) && !ds::Polygon{0xc0}.depthWrite(true));
    constexpr ds::TextureParameters tex{(2u << 30) | (6u << 26) | (3u << 23) | (2u << 20) | 0xd0000u};
    static_assert(tex.width() == 32 && tex.height() == 64 && tex.fractionalAlpha());
    static_assert(tex.coordinates() == ds::Coordinates::Normal);
    static_assert(tex.address(false) == ds::Address::Mirror && tex.address(true) == ds::Address::Clamp);
    static_assert(ds::TextureParameters{1u << 26}.fractionalAlpha());
    static_assert(ds::TextureParameters{1u << 17}.address(true) == ds::Address::Repeat);

    constexpr auto mask = ds::shadowStencil(ds::ShadowPass::Mask);
    constexpr auto shade = ds::shadowStencil(ds::ShadowPass::Shade);
    constexpr auto owner = ds::shadowStencil(ds::ShadowPass::Owner);
    static_assert(mask.test == 1 && mask.depthFail == 2 && mask.pass == 0 && mask.writeMask == 1);
    static_assert(shade.test == 2 && shade.depthFail == 1 && shade.pass == 1 && shade.writeMask == 1);
    static_assert(owner.writeMask == 0x80 && owner.pass == 2 && owner.depthFail == 0);

    const std::int32_t camera[]{4096, 0, 0, 0, 0, 4096, 0, 0, 0, 0, -4096, -4096, 0, 0, -1024, 0};
    float m[4][4]{};
    if (!ds::projection(camera, 0.5f, m) || m[0][1] != 1 || m[1][0] != -0.5f || m[2][3] != -0.125f ||
        m[3][2] != -1) {
        return false;
    }
    const auto w = ds::wProjection(m);
    if (!w.perspective || w.a != 0 || w.b != -0.125f || ds::applyViewport(m, 0xbfff0000u, 0.5f) ||
        ds::applyViewport(m, 0x000000ffu, 0.5f) || !ds::applyViewport(m, 0x8fdf3020u, 0.5f) ||
        m[0][1] != 0.5f || m[1][0] != -0.375f) {
        return false;
    }
    if (!ds::projection(camera, 1.f, m) || !ds::applyViewport(m, 0x5f7f0000u, 1.f) || m[0][2] != 0.5f ||
        m[1][2] != -0.5f || ds::projection(nullptr, 1.f, m) || ds::projection(camera, 0, m) ||
        m[1][2] != -0.5f) {
        return false;
    }

    constexpr auto quarter = ds::uv::centered(4096, 4096, 0, 0, 4096, 0, 64, 32);
    static_assert(quarter[0] == 0 && quarter[1] == 8192 && quarter[2] == 0);
    static_assert(quarter[3] == -2048 && quarter[4] == 0 && quarter[5] == 2097152);
    constexpr auto shifted = ds::uv::centered(4096, 4096, 2048, 0, 0, 4096, 16, 16);
    static_assert(shifted[0] == 4096 && shifted[2] == -524288 && shifted[4] == 4096);
    static_assert(ds::uv::multiply(-1, 1, 12) == 0xffffffffu);
    std::array<ds::UniformRow, 7> fixed{};
    ds::uv::fixedRows({-1, 0, -4097, 0, 4096, 8192}, 16, 32, 32, 64, fixed);
    if (fixed[0][0] != 255 || fixed[1][0] != 15 || fixed[2][0] != 255 || fixed[3][0] != -1 ||
        fixed[4][0] != 4095 || fixed[4][1] != -2 || fixed[4][3] != 2 || fixed[5][0] != 256 ||
        fixed[6][1] != 1.f / 1024) {
        return false;
    }
    const ds::UvCoefficients coefficients{-1, -2147483647 - 1, 2147483647, 0, 31, -32};
    std::array<ds::UniformRow, 16> normal{};
    ds::uv::normalRows(coefficients, {-33, 7}, 16, 64, 32, 128, normal);
    for (unsigned i = 0; i < 6; ++i) {
        std::int64_t reconstructed = 0;
        for (int digit = 6; digit >= 0; --digit) {
            reconstructed = 32 * reconstructed + int(normal[2 * digit + i / 3][i % 3]);
        }
        if (reconstructed != coefficients[i]) {
            return false;
        }
    }
    return normal[14][1] == 1024 && normal[14][2] == 1.f / 512 && normal[15][0] == -33 &&
           normal[15][1] == 7;
}
