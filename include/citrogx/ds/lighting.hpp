// Nintendo DS directional lighting and exact integer digits for PICA200
// vertex shaders. These helpers only use state supplied by the caller.
#ifndef CITROGX_DS_LIGHTING_HPP
#define CITROGX_DS_LIGHTING_HPP

#include <array>
#include <cstddef>
#include <cstdint>

namespace citrogx::ds::lighting {

using Basis = std::array<std::int32_t, 9>; // column-major, 12 fractional bits
using Direction = std::array<std::int16_t, 3>;
using Color = std::array<std::uint8_t, 3>;
using ShineTable = std::array<std::uint8_t, 128>;
using Row = std::array<float, 4>;
template <std::size_t N> using Rows = std::array<Row, N>;

struct Light {
    Direction direction; // direction toward the light, signed 11-bit
    Color color;         // RGB, five bits per channel
    std::int32_t reciprocal;
};

constexpr bool validDirection(const Direction& d) noexcept {
    for (auto component : d) {
        if (component < -512 || component > 511) {
            return false;
        }
    }
    return true;
}

constexpr std::int16_t signed11(std::uint32_t value) noexcept {
    return std::int16_t(int(value & 1023) - int(value & 1024));
}

// Use the signed 11-bit transformed Z before reversing the light direction.
constexpr std::int32_t specularReciprocal(std::int16_t z) noexcept {
    return z == 512 ? 0 : 262144 / (512 - int(z));
}

constexpr Color rgb5(std::uint16_t word) noexcept {
    return {std::uint8_t(word & 31), std::uint8_t((word >> 5) & 31), std::uint8_t((word >> 10) & 31)};
}

// Capture the light with the basis active at its definition. The dot
// products need only bits 12..22, so unsigned 32-bit multiply-adds suffice
// even for negative values and extreme coefficients. Negate AFTER shifting.
constexpr Light transform(const Basis& basis, const Direction& d, std::uint16_t color) noexcept {
    Light light{{}, rgb5(color), 0};
    for (unsigned row = 0; row < 3; ++row) {
        std::uint32_t sum = 0;
        for (unsigned column = 0; column < 3; ++column) {
            sum += std::uint32_t(basis[3 * column + row]) * std::uint32_t(d[column]);
        }
        const auto component = sum >> 12;
        light.direction[row] = signed11(0u - component);
        if (row == 2) {
            light.reciprocal = specularReciprocal(signed11(component));
        }
    }
    return light;
}

constexpr bool validLight(const Light& light) noexcept {
    const auto r = light.reciprocal;
    if (r < -262144 || (r > 131072 && r != 262144)) {
        return false;
    }
    for (unsigned i = 0; i < 3; ++i) {
        if (light.direction[i] < -1024 || light.direction[i] > 1023 || light.color[i] > 31) {
            return false;
        }
    }
    return true;
}

namespace detail {
// With Track enabled, pass initialized rows that mirror the previous upload.
// Disable it for a fresh destination. The compiler omits the previous reads.
template <bool Track> inline void store(float& dst, float value, bool& changed) noexcept {
    if constexpr (Track) {
        if (dst == value) {
            return;
        }
        changed = true;
    }
    dst = value;
}
} // namespace detail

// Three rows for each of four base-64 digits. The last digit needs only
// five bits. The shader performs the dot products, then signed reduction.
template <bool Track = true> inline bool normalRows(const Basis& basis, Rows<12>& out) noexcept {
    bool changed = !Track;
    for (unsigned i = 0; i < 12; ++i) {
        const unsigned shift = (i / 3) * 6;
        for (unsigned c = 0; c < 3; ++c) {
            const auto value = std::uint32_t(basis[3 * c + i % 3]);
            detail::store<Track>(out[i][c], float(((value & 0x7fffffu) >> shift) & 63), changed);
        }
        detail::store<Track>(out[i][3], 0.f, changed);
    }
    return changed;
}

struct LightChanges {
    unsigned count;
    bool directions, colors;
};

// Compact enabled slots into the shader loop in ascending order. Call
// read(slot) only for bits 0..3 selected by mask. Zero the unused rows.
// Negative reciprocals contribute zero before the optional table lookup.
template <bool Track = true, class Read>
inline LightChanges lightRows(unsigned mask, Read read, Rows<4>& directions, Rows<4>& colors) {
    LightChanges result{0, !Track, !Track};
    for (unsigned slot = 0; slot < 4; ++slot) {
        if (!(mask & (1u << slot))) {
            continue;
        }
        const Light light = read(slot);
        auto& d = directions[result.count];
        auto& c = colors[result.count++];
        for (unsigned axis = 0; axis < 3; ++axis) {
            detail::store<Track>(d[axis], float(light.direction[axis]), result.directions);
            detail::store<Track>(c[axis], float(light.color[axis]), result.colors);
        }
        detail::store<Track>(d[3], float(light.reciprocal > 0 ? light.reciprocal : 0),
                             result.directions);
        detail::store<Track>(c[3], 0.f, result.colors);
    }
    for (unsigned i = result.count; i < 4; ++i) {
        for (unsigned j = 0; j < 4; ++j) {
            detail::store<Track>(directions[i][j], 0.f, result.directions);
            detail::store<Track>(colors[i][j], 0.f, result.colors);
        }
    }
    return result;
}

// Four material colors (diffuse, ambient, specular, emission), or 32 toon
// colors. Keep values in the original 0..31 domain for the shader.
template <bool Track = true, std::size_t N>
inline bool colorRows(const std::array<std::uint16_t, N>& palette, Rows<N>& out) noexcept {
    bool changed = !Track;
    for (std::size_t i = 0; i < N; ++i) {
        const auto rgb = rgb5(palette[i]);
        for (unsigned j = 0; j < 3; ++j) {
            detail::store<Track>(out[i][j], float(rgb[j]), changed);
        }
        detail::store<Track>(out[i][3], 0.f, changed);
    }
    return changed;
}

// Pack the 128 table bytes without scaling. The shader indexes the table
// with the upper seven bits of the nine-bit shine and doubles the byte.
template <bool Track = true>
inline bool shininessRows(const ShineTable& table, Rows<32>& out) noexcept {
    bool changed = !Track;
    for (unsigned i = 0; i < table.size(); ++i) {
        detail::store<Track>(out[i / 4][i % 4], float(table[i]), changed);
    }
    return changed;
}

} // namespace citrogx::ds::lighting
#endif
