// Common byte layout of scene and HD materials. Keep signed sums separate from wrapping factors.
#pragma once
#include <cstdint>

namespace citrogx::detail {

template <unsigned P_Color, unsigned P_Sum, unsigned P_Konst, unsigned P_Fog,
          unsigned P_Material, unsigned P_Ambient, class Registers>
inline void registerBytes(const Registers& c, std::uint8_t* v) {
#if !defined(CITROGX_SCALAR) && defined(__3DS__) && defined(__ARMEL__) && defined(__ARM_FEATURE_SIMD32) && !defined(__thumb__)
    // Pair alternate channels so the two halfword results interleave as RGBA.
    // Registers only needs halfword alignment and v can start at any byte.
#pragma GCC unroll 3
    for (unsigned r = 0; r < 3; ++r) {
        std::uint32_t rg, ba;
        __builtin_memcpy(&rg, c.color[r], sizeof rg);
        __builtin_memcpy(&ba, c.color[r] + 2, sizeof ba);
        std::int32_t rb, ga;
        __asm__("pkhbt %0, %1, %2, lsl #16" : "=r"(rb) : "r"(rg), "r"(ba));
        __asm__("pkhtb %0, %1, %2, asr #16" : "=r"(ga) : "r"(ba), "r"(rg));
        // Factors wrap to the low byte. Summands saturate each signed halfword independently.
        const std::uint32_t low = __builtin_arm_uxtb16(rb) | (std::uint32_t(__builtin_arm_uxtb16(ga)) << 8);
        const std::uint32_t sum = __builtin_arm_usat16(rb, 8) | (std::uint32_t(__builtin_arm_usat16(ga, 8)) << 8);
        __builtin_memcpy(v + P_Color + 4 * r, &low, sizeof low);
        __builtin_memcpy(v + P_Sum + 4 * r, &sum, sizeof sum);
    }
    __builtin_memcpy(v + P_Konst, c.konst, sizeof c.konst);
    __builtin_memcpy(v + P_Fog, c.fog, 3);
    v[P_Fog + 3] = 255;
    __builtin_memcpy(v + P_Material, c.material, sizeof c.material);
    __builtin_memcpy(v + P_Ambient, c.ambient, sizeof c.ambient);
#else
    for (unsigned r = 0; r < 3; ++r) {
        for (unsigned i = 0; i < 4; ++i) {
            v[P_Color + 4 * r + i] = std::uint8_t(c.color[r][i]);
            const int value = c.color[r][i];
            v[P_Sum + 4 * r + i] = std::uint8_t(value < 0 ? 0 : value > 255 ? 255 : value);
        }
    }
    for (unsigned r = 0; r < 4; ++r) {
        for (unsigned i = 0; i < 4; ++i) {
            v[P_Konst + 4 * r + i] = c.konst[r][i];
        }
    }
    for (unsigned i = 0; i < 4; ++i) {
        v[P_Fog + i] = i < 3 ? c.fog[i] : 255;
        v[P_Material + i] = c.material[i];
        v[P_Ambient + i] = c.ambient[i];
    }
#endif
}
} // namespace citrogx::detail
