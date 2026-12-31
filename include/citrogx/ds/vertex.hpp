// Native ARM11 vertex colors for meshes with shared normals.
// Prepare once per material and cache colors by the packed normal.
#ifndef CITROGX_DS_VERTEX_HPP
#define CITROGX_DS_VERTEX_HPP
#include "lighting.hpp"
#include <algorithm>
#include <cstring>
namespace citrogx::ds::lighting {
struct Material {
    std::uint16_t diffuse{}, ambient{}, specular{}, emission{}; // low 15 bits, RGB5
    std::uint8_t mask{};                                        // one bit per enabled light
    bool use_shininess{}, toon{}, grey{};
};
using ToonTable = std::array<std::uint16_t, 32>;
// Pass validated normals and lights. read(slot) is called exactly once
// for each enabled light. No caller-owned references survive construction.
class PreparedVertexLighting {
public:
    PreparedVertexLighting() = default;
    template <class Read>
    PreparedVertexLighting(const Basis& basis, const Material& material, Read read,
                           const ShineTable& shine, const ToonTable& toon) noexcept;
    std::array<std::uint8_t, 4> colour(const std::array<std::int16_t, 3>&) const noexcept;

private:
    Basis normal_{};
    struct Product {
        std::array<std::int16_t, 3> direction{};
        std::array<std::uint32_t, 3> diffuse{}, specular{};
        std::int32_t reciprocal = 0;
    };
    std::array<Product, 4> light_{};
    std::array<std::uint32_t, 3> base_{};
    std::array<std::uint8_t, 128> shininess_{};
    std::array<std::uint16_t, 32> toon_{};
    unsigned count_ = 0;
    bool specular_ = false, table_ = false, toon_mode_ = false, grey_ = false;
};
namespace detail {
static_assert((std::int32_t(-1) >> 1) == -1,
              "Lighting requires arithmetic signed shifts on the detected compiler");
template <unsigned Bits> inline int signed_bits(std::int32_t value) noexcept {
    const auto low = std::uint32_t(value) & ((1u << Bits) - 1);
    return low & (1u << (Bits - 1)) ? int(low) - int(1u << Bits) : int(low);
}
} // namespace detail
template <class Read>
inline PreparedVertexLighting::PreparedVertexLighting(const Basis& basis, const Material& m, Read read,
                                                      const ShineTable& shine,
                                                      const ToonTable& toon) noexcept
    : normal_(basis), specular_(m.specular != 0), table_(m.specular && m.use_shininess),
      toon_mode_(m.toon), grey_(m.grey) {

    for (unsigned c = 0; c < 3; ++c) {
        base_[c] = std::uint32_t((m.emission >> (c * 5)) & 31) << 14;
    }
    for (unsigned slot = 0; slot < 4; ++slot) {
        if (!(m.mask & (1u << slot))) {
            continue;
        }
        const Light source = read(slot);
        auto& light = light_[count_++];
        light.direction = source.direction;
        light.reciprocal = std::max<std::int32_t>(0, source.reciprocal);
        for (unsigned c = 0; c < 3; ++c) {
            light.diffuse[c] = ((m.diffuse >> (c * 5)) & 31) * source.color[c];
            light.specular[c] = ((m.specular >> (c * 5)) & 31) * source.color[c];
            base_[c] += (((m.ambient >> (c * 5)) & 31) * source.color[c]) << 9;
        }
    }
    if (count_ && table_) {
        shininess_ = shine;
    }
    if (toon_mode_) {
        toon_ = toon;
    }
}
inline std::array<std::uint8_t, 4>
PreparedVertexLighting::colour(const std::array<std::int16_t, 3>& source) const noexcept {
    auto acc = base_;
    if (count_) {
        int normal[3];
        for (unsigned row = 0; row < 3; ++row) {
            // Only bits12..22 survive >>12/signed11. Low32-bit products
            // preserve these bits even when the wide mathematical sum wraps.
            std::uint32_t sum = 0;
            for (unsigned axis = 0; axis < 3; ++axis) {
                sum += std::uint32_t(source[axis]) * std::uint32_t(normal_[axis * 3 + row]);
            }
            const auto bits = sum << 9;
            std::int32_t signed_word;
            std::memcpy(&signed_word, &bits, 4);
            normal[row] = signed_word >> 21;
        }
        for (unsigned slot = 0; slot < count_; ++slot) {
            const auto& light = light_[slot];
            int dot = 0;
            for (unsigned axis = 0; axis < 3; ++axis) {
                dot += (int(light.direction[axis]) * normal[axis]) >> 9;
            }
            int shine = 0;
            if (dot > 0) {
                const auto diffuse = detail::signed_bits<11>(dot);
                for (unsigned c = 0; c < 3; ++c) {
                    acc[c] += (light.diffuse[c] * std::uint32_t(diffuse)) & 0xfffffu;
                }
                if (specular_) {
                    const auto half = detail::signed_bits<11>(dot + normal[2]);
                    const auto square = (half * half >> 10) & 1023;
                    // square<=1023 and reciprocal<=262144: signed32 product.
                    const auto value = (square * light.reciprocal >> 8) - 512;
                    if (value >= 0) {
                        shine = std::clamp(detail::signed_bits<14>(value), 0, 511);
                    }
                }
            }
            if (table_) {
                shine = int(shininess_[unsigned(shine) >> 2]) * 2;
            }
            for (unsigned c = 0; c < 3; ++c) {
                acc[c] += light.specular[c] * unsigned(shine);
            }
        }
    }
    std::array<unsigned, 3> rgb{};
    for (unsigned c = 0; c < 3; ++c) {
        rgb[c] = unsigned(std::min<std::uint32_t>(31, acc[c] >> 14));
    }
    if (toon_mode_) {
        const auto colour = toon_[rgb[0]];
        for (unsigned c = 0; c < 3; ++c) {
            rgb[c] = (colour >> (c * 5)) & 31;
        }
    } else if (grey_) {
        rgb[1] = rgb[2] = rgb[0];
    }
    return {std::uint8_t((rgb[0] << 3) | (rgb[0] >> 2)), std::uint8_t((rgb[1] << 3) | (rgb[1] >> 2)),
            std::uint8_t((rgb[2] << 3) | (rgb[2] >> 2)), 255};
}
} // namespace citrogx::ds::lighting
#endif
