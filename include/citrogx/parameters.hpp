#ifndef CITROGX_PARAMETERS_HPP
#define CITROGX_PARAMETERS_HPP

#include "citrogx/native_format.h"
#include "citrogx/detail/register_bytes.hpp"

namespace citrogx::native {

// RGBA registers for a surface.
struct Registers {
    std::int16_t color[3][4]; // C0, C1, C2
    std::uint8_t konst[4][4]; // K0 to K3
    std::uint8_t fog[4], material[4], ambient[4];
};

constexpr std::uint8_t clampByte(int v) {
    return std::uint8_t(v < 0 ? 0 : v > 255 ? 255 : v);
}

// Set unused or invalid derived results to zero.
inline void parametersOf(const Look& look, const Registers& c, std::uint8_t (&v)[P_Count]) {
    v[P_Zero] = 0;
    v[P_One] = 255;
    for (unsigned n = 1; n < 8; ++n) {
        v[P_Eighth + n] = std::uint8_t(32 * n);
    }
    v[9] = v[10] = v[11] = 0;
    ::citrogx::detail::registerBytes<P_Color, P_Sum, P_Konst, P_Fog, P_Material, P_Ambient>(c, v);
    for (unsigned i = P_Derived; i < P_Sum; ++i) {
        v[i] = 0;
    }
    for (unsigned i = 0; i < look.derivedCount && i < P_Sum - P_Derived; ++i) {
        const Derived& d = look.derived[i];
        const auto valid = [i](unsigned p) { return p < P_Derived + i || (p >= P_Sum && p < P_Count); };
        if (!valid(d.a) || !valid(d.b) || !valid(d.c) || !valid(d.d) || d.scale > 2) {
            continue;
        }
        const int w = v[d.c] + (v[d.c] >> 7), m = (v[d.a] * (256 - w) + v[d.b] * w + 128) >> 8;
        const int r = (v[d.d] + (d.subtract ? -m : m)) * (1 << d.scale);
        v[P_Derived + i] = d.wrap ? std::uint8_t(r) : clampByte(r);
    }
}

} // namespace citrogx::native

#endif // CITROGX_PARAMETERS_HPP
