// Whether shapes made by hand hold only usable numbers: two of them at a time. One that is no number, or beyond every
// place, can stop the GPU.
#pragma once
#include "render/render.hpp"

#include <cstdint>
#if defined(__ARM_FEATURE_SIMD32)
#include <arm_acle.h>
#endif

namespace render::usables {

constexpr std::uint32_t kBeyond = 0x5E800000;               // 2 to the power of 62, as the bits of a float

// Bit 15 or 31 of the result is set if one of the two is beyond. The upper halves of the floats decide.
inline std::uint32_t beyond2(std::uint32_t a, std::uint32_t b) {
    const std::uint32_t pair = ((a & 0xFFFF0000) | b >> 16) & 0x7FFF7FFF;
    constexpr std::uint32_t most = 0x8000 - (kBeyond >> 16);
#if defined(__ARM_FEATURE_SIMD32)
    return __uadd16(pair, most << 16 | most);
#else
    return (pair + (most << 16 | most));                    // Nothing is carried: 0x7FFF + 0x2180 fits in 16 bits
#endif
}

template <class V> inline bool usable(const V* v, std::uint32_t count) {
    std::uint32_t all = 0;
    for (const V* const end = v + count; v != end; ++v) {
        const auto* const w = reinterpret_cast<const std::uint32_t*>(v);
        __builtin_prefetch(w + 24);                         // Nobody on this core has read them yet
        if constexpr (sizeof(V) == sizeof(PlainVertex)) all |= beyond2(w[0], w[1]) | beyond2(w[2], w[2]);
        else if constexpr (sizeof(V) == sizeof(Vertex)) all |= beyond2(w[0], w[1]) | beyond2(w[2], w[3]) | beyond2(w[4], w[4]);
        else {                                              // Words 3 and 4 are the movement
            all |= beyond2(w[0], w[1]) | beyond2(w[2], w[5]);
            if constexpr (sizeof(V) == sizeof(MovingVertex)) all |= beyond2(w[6], w[6]);
            else all |= beyond2(w[6], w[7]) | beyond2(w[8], w[8]);
        }
    }
    return !(all & 0x80008000);
}

// The highest index
inline unsigned highest(const std::uint16_t* i, std::uint32_t count) {
    unsigned most = 0;
    if (count && reinterpret_cast<std::uintptr_t>(i) & 2) most = *i++, --count;
#if defined(__ARM_FEATURE_SIMD32)
    std::uint32_t two = 0;
    for (; count >= 4; i += 4, count -= 4) {
        const auto* const w = reinterpret_cast<const std::uint32_t*>(i);
        if (!(reinterpret_cast<std::uintptr_t>(w) & 24)) __builtin_prefetch(w + 16);
        const std::uint32_t a = w[0], b = w[1];
        __usub16(a, two), two = __sel(a, two);
        __usub16(b, two), two = __sel(b, two);
    }
    most = most > two >> 16 ? most : two >> 16;
    most = most > (two & 0xFFFF) ? most : two & 0xFFFF;
#endif
    for (; count; --count, ++i) most = most > *i ? most : *i;
    return most;
}

} // namespace render::usables
