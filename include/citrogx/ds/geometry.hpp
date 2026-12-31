// Static DS register fields, fixed-point texture transforms and native PICA
// draw state. The caller chooses the policy for unsupported material modes.
#ifndef CITROGX_DS_GEOMETRY_HPP
#define CITROGX_DS_GEOMETRY_HPP

#include <array>
#include <cmath>
#include <cstdint>

namespace citrogx::ds {

enum class PolygonMode : std::uint8_t { Modulate, Decal, Toon, Shadow };
enum class Faces : std::uint8_t { None, Back, Front, Both };
enum class Coordinates : std::uint8_t { Direct, Transform, Normal, Position };
enum class Address : std::uint8_t { Clamp, Repeat, Mirror };

// POLYGON_ATTR specifies the faces to KEEP. A surface with Faces::Front
// therefore uses back-face culling. Alpha zero requests wireframe.
struct Polygon {
    std::uint32_t bits;
    constexpr unsigned lights() const { return bits & 15; }
    constexpr PolygonMode mode() const { return PolygonMode((bits >> 4) & 3); }
    constexpr Faces faces() const { return Faces((bits >> 6) & 3); }
    constexpr bool translucentDepth() const { return (bits & (1u << 11)) != 0; }
    constexpr bool equalDepth() const { return (bits & (1u << 14)) != 0; }
    constexpr bool fog() const { return (bits & (1u << 15)) != 0; }
    constexpr unsigned alpha() const { return (bits >> 16) & 31; }
    constexpr unsigned alpha8() const { return alpha() * 255 / 31; }
    constexpr unsigned id() const { return (bits >> 24) & 63; }
    constexpr bool depthWrite(bool fractionalTexture) const {
        // A wireframe has opaque edges, although its alpha field is zero.
        return translucentDepth() || (!fractionalTexture && (alpha() == 31 || !alpha()));
    }
};

// TEXIMAGE_PARAM. A flip bit has no effect unless that axis repeats.
struct TextureParameters {
    std::uint32_t bits;
    constexpr unsigned width() const { return 8u << ((bits >> 20) & 7); }
    constexpr unsigned height() const { return 8u << ((bits >> 23) & 7); }
    constexpr bool fractionalAlpha() const {
        const unsigned format = (bits >> 26) & 7;
        return format == 1 || format == 6; // A3I5, A5I3
    }
    constexpr Coordinates coordinates() const { return Coordinates(bits >> 30); }
    constexpr Address address(bool t) const {
        const auto flags = bits >> (16 + unsigned(t));
        return !(flags & 1) ? Address::Clamp : (flags & 4) ? Address::Mirror : Address::Repeat;
    }
};

// One stencil bit marks a volume on depth failure. A visible owner sets a
// separate bit. Equality against the whole byte excludes the owner while
// shading. Clear the volume bit on either depth result of that shading pass.
enum class ShadowPass : std::uint8_t { Off, Mask, Shade, Owner };
struct StencilState {
    std::uint8_t test, writeMask, depthFail, pass; // PICA register fields
};
inline constexpr auto kShadowStencil = [] {
    constexpr std::uint8_t always = 1, equal = 2, keep = 0, zero = 1, replace = 2;
    return std::array<StencilState, 4>{{{always, 0xff, keep, keep},
                                        {always, 1, replace, keep},
                                        {equal, 1, zero, zero},
                                        {always, 0x80, keep, replace}}};
}();
constexpr StencilState shadowStencil(ShadowPass stage) {
    const unsigned index = unsigned(stage);
    return kShadowStencil[index < kShadowStencil.size() ? index : 0];
}

// The camera supplies a column-major 20.12 matrix. Rotate to portrait and
// convert clip Z from [-W,W] to [-W,0]. Horizontal scale 1 preserves the
// original projection. The caller can narrow it for a wider display.
inline bool projection(const std::int32_t* matrix, float horizontal, float (&out)[4][4]) noexcept {
    if (!matrix || !(horizontal > 0 && horizontal <= 1)) {
        return false;
    }
    constexpr float unit = 1.f / 4096;
    for (unsigned column = 0; column < 4; ++column, matrix += 4) {
        const float w = float(matrix[3]) * unit;
        out[0][column] = float(matrix[1]) * unit;
        out[1][column] = -horizontal * (float(matrix[0]) * unit);
        out[2][column] = (float(matrix[2]) * unit - w) * 0.5f;
        out[3][column] = w;
    }
    return true;
}

// Inclusive DS viewport, packed x0,y0,x1,y1 from the least significant
// byte. Y grows upward. Invalid bounds and a full viewport leave the
// portrait matrix unchanged and return false. Scissor the draw separately.
inline bool applyViewport(float (&matrix)[4][4], std::uint32_t packed, float horizontal) noexcept {
    const unsigned l = packed & 255, b = (packed >> 8) & 255;
    const unsigned r = (packed >> 16) & 255, t = packed >> 24;
    if (l > r || b > t || t >= 192 || packed == 0xbfff0000u || !(horizontal > 0 && horizontal <= 1)) {
        return false;
    }
    const float sx = float(r + 1 - l) / 256, sy = float(t + 1 - b) / 192;
    const float dx = horizontal * (float(r + 1 + l) / 256 - 1);
    const float dy = float(t + 1 + b) / 192 - 1;
    for (unsigned c = 0; c < 4; ++c) {
        matrix[0][c] = sy * matrix[0][c] + dy * matrix[3][c];
        matrix[1][c] = sx * matrix[1][c] - dx * matrix[3][c];
    }
    return true;
}

struct WProjection {
    float a = 0, b = 0;
    bool perspective = false;
};
// Coefficients for wDepth() and FogRamp::lookup() in ds.hpp.
// Eliminating eye-space Z from the last two rows gives clip Z = a*W+b.
inline WProjection wProjection(const float (&m)[4][4]) noexcept {
    if (!(std::fabs(m[3][2]) > 1e-12f)) {
        return {};
    }
    const float a = m[2][2] / m[3][2];
    const float b = m[2][3] - a * m[3][3];
    return {a, b, b != 0 && std::isfinite(a) && std::isfinite(b)};
}

using UvCoefficients = std::array<std::int32_t, 6>;
using UniformRow = std::array<float, 4>;

namespace uv {
constexpr std::int32_t signedWord(std::uint32_t x) {
    return x <= 0x7fffffffu ? std::int32_t(x) : -1 - std::int32_t(~x);
}
constexpr std::uint32_t multiply(std::int32_t a, std::int32_t b, unsigned shift) {
    const auto bits = std::uint64_t(std::int64_t(a) * b);
    return shift < 64 ? std::uint32_t(bits >> shift) : 0u;
}

// Scale and rotate around the image center. Inputs use 12 fractional bits.
// Output rows act on texels with four fractional bits. Narrow products
// before dividing by the aspect ratio, retaining the DS word wrap.
constexpr UvCoefficients centered(std::int32_t sx, std::int32_t sy, std::int32_t tx, std::int32_t ty,
                                  std::int16_t sine, std::int16_t cosine, unsigned w, unsigned h) {
    if (!w || !h || w > 1024 || h > 1024) {
        return {};
    }
    const auto xx = multiply(sx, cosine, 12), xy = multiply(sx, sine, 12);
    const auto yy = multiply(sy, cosine, 12), yx = multiply(sy, sine, 12);
    const auto u = w * (8u * (std::uint32_t(sx) - xx - xy) - multiply(sx, tx, 8));
    const auto v = h * (8u * (yx - yy - std::uint32_t(sy) + 8192u) + multiply(sy, ty, 8));
    return {signedWord(xx), signedWord(w * xy) / std::int32_t(h),
            signedWord(u),  signedWord(0u - h * yx) / std::int32_t(w),
            signedWord(yy), signedWord(v)};
}

// Packing small integer digits keeps the shader's products exact in f24.
// Coefficients are row-major 2x3. Source and sampled extents are positive
// texture dimensions, possibly different when the selected image changes.
inline void fixedRows(const UvCoefficients& m, unsigned w, unsigned h, unsigned sampledW,
                      unsigned sampledH, std::array<UniformRow, 7>& out) noexcept {
    for (unsigned k = 0; k < 4; ++k) {
        const auto v = std::uint32_t(m[k + k / 2]);
        out[0][k] = float(v & 255);
        out[1][k] = float((v >> 8) & 15);
        out[2][k] = float((v >> 12) & 255);
        out[3][k] = float(int((v >> 20) & 127) - int((v >> 20) & 128));
    }
    for (unsigned axis = 0; axis < 2; ++axis) {
        const auto offset = std::uint32_t(m[2 + axis * 3]);
        out[4][2 * axis] = float(offset & 4095);
        out[4][2 * axis + 1] = float(int((offset >> 12) & 32767) - int((offset >> 12) & 32768));
    }
    out[5] = {float(w) * 16, float(h) * 16, 0, 0};
    out[6] = {1.f / (16 * sampledW), 1.f / (16 * sampledH), 0, 0};
}

// Normal-generated coordinates use six unsigned base-32 digits followed
// by one signed two-bit digit. Offset is the latched pair in 12.4 format.
inline void normalRows(const UvCoefficients& m, const std::array<std::int16_t, 2>& offset, unsigned w,
                       unsigned h, unsigned sampledW, unsigned sampledH,
                       std::array<UniformRow, 16>& out) noexcept {
    for (unsigned i = 0; i < 14; ++i) {
        const unsigned shift = 5 * (i / 2);
        for (unsigned component = 0; component < 3; ++component) {
            const auto part = std::uint32_t(m[3 * (i & 1) + component]) >> shift;
            out[i][component] = float(shift == 30 ? int(part & 1) - int(part & 2) : int(part & 31));
        }
        out[i][3] = 0;
    }
    out[14] = {float(w) * 16, float(h) * 16, 1.f / (16 * sampledW), 1.f / (16 * sampledH)};
    out[15] = {float(offset[0]), float(offset[1]), 0, 0};
}
} // namespace uv
} // namespace citrogx::ds
#endif
