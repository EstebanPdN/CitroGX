// The table of bytes that a look picks its colours from, made from the material's live registers.
// One piece of arithmetic for both sides: the Mac's converter checks every look with it, the console draws with it.
#ifndef WW_RENDER_PARAMETERS_HPP
#define WW_RENDER_PARAMETERS_HPP

#include "render/native_format.h"
#include <citrogx/detail/register_bytes.hpp>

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
    ::citrogx::detail::registerBytes<P_Color, P_Sum, P_Konst, P_Fog, P_Material, P_Ambient>(c, v);
    for (unsigned i = 0; i < look.derivedCount; ++i) {
        const Derived& d = look.derived[i];
        const int w = v[d.c] + (v[d.c] >> 7), m = (v[d.a] * (256 - w) + v[d.b] * w + 128) >> 8;
        const int r = (v[d.d] + (d.subtract ? -m : m)) * (1 << d.scale);
        v[P_Derived + i] = d.wrap ? std::uint8_t(r) : clampByte(r);
    }
}

} // namespace native

#endif // WW_RENDER_PARAMETERS_HPP
