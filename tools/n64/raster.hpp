// Resolve render-mode fields at import time for ports with explicit depth and alpha tests.
#ifndef CITROGX_TOOLS_N64_RASTER_HPP
#define CITROGX_TOOLS_N64_RASTER_HPP
#include <citrogx/hand.hpp>
#include <citrogx/n64.h>
#include <algorithm>

namespace fast3d {

enum class RasterPolicy { Layer, Explicit };

struct Raster {
    N64Pixel pixel{};
    bool fog{}, valid{};
};

// Use the selected blender cycle and keep alpha discard, blending and depth writes independent.
constexpr Raster raster(std::uint32_t low, bool twoCycles, bool zBuffer, std::uint8_t blendAlpha) {
    using namespace citrogx;
    using native::Compare;
    const auto blender = [low](unsigned shift) {
        return ((low >> (28 + shift)) & 3) << 6 | ((low >> (24 + shift)) & 3) << 4 |
               ((low >> (20 + shift)) & 3) << 2 | ((low >> (16 + shift)) & 3);
    };
    const unsigned last = blender(twoCycles ? 0 : 2);
    const bool over = last == 0x04; // input * alpha + memory * (1 - alpha)
    const bool fog = twoCycles && blender(2) == 0xe0;
    if ((!over && last != 0x05 && last != 0x32) || (low & 3) > 1 ||
        (twoCycles && !fog && blender(2) != last && blender(2) != 0x32)) {
        return {};
    }
    const bool decal = (low & 0xc00) == 0xc00;
    const bool test = (zBuffer || (low & 4)) && (low & 0x10);
    const auto depth = test ? (decal ? Compare::GreaterEqual : Compare::Greater) : Compare::Always;
    const unsigned threshold = std::max(low & 1 ? unsigned(blendAlpha) : 0u, low & 0x1000 ? 127u : 0u);
    const auto alpha = native::alphaWord(low & 0x1001 ? Compare::Greater : Compare::Always, threshold);
    const auto p = hand::pixels(over ? hand::Over : hand::Opaque, {depth, (low & 0x20) != 0},
                                native::Cull::None, alpha);
    return {{p.alphaTest, p.blend, p.depth, decal ? 0.002f : 0.f}, fog, true};
}
} // namespace fast3d
#endif
