// CPU helpers for indexed geometry. Run before submitting the mesh.
// The caller owns all storage, including scratch space.
#ifndef CITROGX_NORMALS_HPP
#define CITROGX_NORMALS_HPP

#include "citrogx/render.hpp"

#include <cmath>
#include <cstring>
#include <span>

namespace citrogx::normals {

struct Vector {
    float x, y, z;
};
static_assert(sizeof(Vector) == 12);

struct Scratch {
    Vector position, sum;
};

enum class Winding { Clockwise, Counterclockwise };

namespace detail {
inline Vector subtract(Vector a, Vector b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

inline Vector cross(Vector a, Vector b) {
    return {a.y*b.z - a.z*b.y, a.z*b.x - a.x*b.z, a.x*b.y - a.y*b.x};
}

inline bool finite(Vector a) {
    return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z);
}

inline bool normalize(Vector& a) {
    const float square = a.x*a.x + a.y*a.y + a.z*a.z;
    if (!(square > 0) || !std::isfinite(square)) return false;
    const float scale = 1.f / std::sqrt(square);
    a = {a.x*scale, a.y*scale, a.z*scale};
    return finite(a);
}

inline bool valid(const Matrix& matrix) {
    const auto& m = matrix.m;
    for (const auto& row : m)
        for (float value : row)
            if (!std::isfinite(value)) return false;
    const Vector c = cross({m[1][0], m[1][1], m[1][2]}, {m[2][0], m[2][1], m[2][2]});
    const float det = m[0][0]*c.x + m[0][1]*c.y + m[0][2]*c.z;
    return det != 0 && std::isfinite(det);
}

template<class A, class B>
inline bool overlaps(std::span<A> a, std::span<B> b) {
    if (a.empty() || b.empty()) return false;
    const auto x = reinterpret_cast<std::uintptr_t>(a.data());
    const auto y = reinterpret_cast<std::uintptr_t>(b.data());
    return x <= y ? y - x < a.size_bytes() : x - y < b.size_bytes();
}
} // namespace detail

// Supply one group of packed vertices with slot 1 already reserved.
// The first 12 bytes are XYZ floats. The next 8 are signed shorts for
// normal XYZ and the matrix row. W is zero for a rigid mesh. For skinning,
// supply the group palette in slot order and set W to three times the slot.
// Use separate storage for vertices, indices, palette and scratch.
// On failure the vertex bytes remain unchanged. Scratch contents are unspecified.
inline bool generate(std::span<std::byte> vertices, std::size_t stride,
                     std::span<const std::uint16_t> indices, std::span<Scratch> scratch,
                     std::span<const Matrix> palette = {}, Winding winding = Winding::Clockwise) {
    if (stride < 20 || stride > 255 || stride % 4 || vertices.empty() || vertices.size() % stride ||
        indices.empty() || indices.size() % 3 || palette.size() > native::kGroupMatrices ||
        (winding != Winding::Clockwise && winding != Winding::Counterclockwise)) return false;
    const auto count = vertices.size() / stride;
    if (count > 65536 || scratch.size() < count) return false;
    scratch = scratch.first(count);
    if (detail::overlaps(vertices, scratch) || detail::overlaps(vertices, indices) ||
        detail::overlaps(vertices, palette) || detail::overlaps(scratch, indices) ||
        detail::overlaps(scratch, palette)) return false;
    for (const Matrix& matrix : palette) if (!detail::valid(matrix)) return false;

    const auto row = [&](std::size_t i) {
        std::uint16_t value;
        std::memcpy(&value, vertices.data() + i*stride + 18, sizeof value);
        return value;
    };
    for (std::size_t i = 0; i < count; ++i) {
        Vector p;
        std::memcpy(&p, vertices.data() + i*stride, sizeof p);
        const unsigned r = row(i);
        if (r % 3 || (palette.empty() ? r != 0 : r / 3 >= palette.size())) return false;
        if (!palette.empty()) {
            const auto& m = palette[r / 3].m;
            // Subtract the common translation before adding local detail.
            const auto at = [&](unsigned k) {
                return m[k][0]*p.x + m[k][1]*p.y + m[k][2]*p.z + (m[k][3] - palette[0].m[k][3]);
            };
            p = {at(0), at(1), at(2)};
        }
        if (!detail::finite(p)) return false;
        scratch[i] = {p, {}};
    }

    // Unnormalized crosses weight shared vertices by triangle area.
    for (std::size_t i = 0; i < indices.size(); i += 3) {
        const auto a = indices[i], b = indices[i + 1], c = indices[i + 2];
        if (a >= count || b >= count || c >= count) return false;
        const auto first = detail::subtract(scratch[b].position, scratch[a].position);
        const auto second = detail::subtract(scratch[c].position, scratch[a].position);
        const auto n = winding == Winding::Clockwise ? detail::cross(second, first)
                                                      : detail::cross(first, second);
        for (auto index : indices.subspan(i, 3)) {
            auto& sum = scratch[index].sum;
            sum.x += n.x;
            sum.y += n.y;
            sum.z += n.z;
        }
    }

    for (std::size_t i = 0; i < count; ++i) {
        Vector& n = scratch[i].sum;
        if (!palette.empty()) {
            // Transform back to each joint's local normal space. The shader
            // applies the inverse transpose at draw time.
            const auto& m = palette[row(i) / 3].m;
            const auto local = [&](unsigned k) { return m[0][k]*n.x + m[1][k]*n.y + m[2][k]*n.z; };
            n = {local(0), local(1), local(2)};
        }
        if (!detail::normalize(n)) return false;
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto n = scratch[i].sum;
        constexpr float scale = float(native::kNormalOne);
        const std::int16_t xyz[]{std::int16_t(n.x*scale), std::int16_t(n.y*scale), std::int16_t(n.z*scale)};
        std::memcpy(vertices.data() + i*stride + 12, xyz, sizeof xyz);
    }
    return true;
}

// Approximate parallel rays near origin with a distant, unattenuated
// point light. Ray points from the light toward the scene. RGB is
// nonnegative. Keep distance large relative to the lit area. The upper
// bound leaves room for a squared distance in PICA floating point.
inline bool directionalLight(Light& output, Vector ray, Vector origin, Vector rgb, float distance) {
    if (!(distance > 0 && distance <= 0x1p30f) || !detail::normalize(ray) ||
        !detail::finite(origin) || !detail::finite(rgb) || rgb.x < 0 || rgb.y < 0 || rgb.z < 0)
        return false;
    const Vector place{origin.x - ray.x*distance, origin.y - ray.y*distance, origin.z - ray.z*distance};
    if (!detail::finite(place) || (place.x == origin.x && place.y == origin.y && place.z == origin.z))
        return false;
    output = {{place.x, place.y, place.z}, {rgb.x, rgb.y, rgb.z, 0}, 0};
    return true;
}
} // namespace citrogx::normals

#endif
