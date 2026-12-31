// The table of bytes that a look picks its colours from, made from the material's live registers.
// One piece of arithmetic for both sides: the Mac's converter checks every look with it, the console draws with it.
#ifndef WW_RENDER_PARAMETERS_HPP
#define WW_RENDER_PARAMETERS_HPP

#include "render/native_format.h"

namespace native {

// The colours of a material that the game changes while it runs.
struct Registers {
    std::int16_t color[3][4];        // C0, C1, C2
    std::uint8_t konst[4][4];        // K0 to K3
    std::uint8_t fog[4], material[4], ambient[4];
};

constexpr std::uint8_t clampByte(int v) { return std::uint8_t(v < 0 ? 0 : v > 255 ? 255 : v); }

inline void parametersOf(const Look& look, const Registers& c, std::uint8_t (&v)[P_Count]) {
    v[P_Zero] = 0;
    v[P_One] = 255;
    for (unsigned n = 1; n < 8; ++n) v[P_Eighth + n] = std::uint8_t(32 * n);
    v[9] = v[10] = v[11] = 0;
#if defined(__3DS__) && defined(__ARMEL__) && defined(__ARM_FEATURE_SIMD32) && !defined(__thumb__)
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
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned i = 0; i < 4; ++i) {
            v[P_Color + 4 * r + i] = std::uint8_t(c.color[r][i]);
            v[P_Sum + 4 * r + i] = clampByte(c.color[r][i]);
        }
    for (unsigned r = 0; r < 4; ++r)
        for (unsigned i = 0; i < 4; ++i) v[P_Konst + 4 * r + i] = c.konst[r][i];
    for (unsigned i = 0; i < 4; ++i) {
        v[P_Fog + i] = i < 3 ? c.fog[i] : 255;
        v[P_Material + i] = c.material[i];
        v[P_Ambient + i] = c.ambient[i];
    }
#endif
    for (unsigned i = 0; i < look.derivedCount; ++i) {
        const Derived& d = look.derived[i];
        const int w = v[d.c] + (v[d.c] >> 7), m = (v[d.a] * (256 - w) + v[d.b] * w + 128) >> 8;
        const int r = (v[d.d] + (d.subtract ? -m : m)) * (1 << d.scale);
        v[P_Derived + i] = d.wrap ? std::uint8_t(r) : clampByte(r);
    }
}

} // namespace native

#endif // WW_RENDER_PARAMETERS_HPP
