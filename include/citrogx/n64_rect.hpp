// Native screen rectangles. Producers supply typed values, never instruction words.
#ifndef CITROGX_N64_RECT_HPP
#define CITROGX_N64_RECT_HPP

#include "citrogx/hand.hpp"
#include "citrogx/n64.hpp"
#include <algorithm>

namespace citrogx::n64::rect {

// Signed quarter pixels allow a viewport to extend off the LCD. Exclusive right and bottom,
// except for fill and copy cycles. Use a full LCD viewport and an identity pose with canvas().
struct Box {
    std::int16_t left, top, right, bottom;
};
struct Clip {
    int x, y, width, height;
};
struct Projection {
    float m[4][4];
};
struct Screen {
    int width = 400, height = 240;
    Box logical{0, 0, 320 * 4, 240 * 4}; // For square pixels on the upper LCD use {-160,0,1440,960}.

    constexpr bool valid() const {
        return width > 0 && width <= 400 && height > 0 && height <= 240 &&
               logical.right > logical.left && logical.bottom > logical.top;
    }

    // Map shared edges identically in adjacent views. An empty intersection rejects all pixels.
    constexpr Clip scissor(Box b) const {
        if (!valid()) {
            return {};
        }
        const auto edge = [](int x, int lo, int hi, int size) {
            const int span = hi - lo;
            return (std::clamp(x - lo, 0, span) * size + span / 2) / span;
        };
        const int x = edge(b.left, logical.left, logical.right, width);
        const int y = edge(b.top, logical.top, logical.bottom, height);
        return {x, y, std::max(0, edge(b.right, logical.left, logical.right, width) - x),
                std::max(0, edge(b.bottom, logical.top, logical.bottom, height) - y)};
    }

    // Fold a fractional or partially visible camera viewport into its projection. Keep z and w.
    constexpr void viewport(Box b, float (&p)[4][4]) const {
        if (!valid()) {
            return;
        }
        const float dx = 1.f / (logical.right - logical.left);
        const float dy = 1.f / (logical.bottom - logical.top);
        const float sx = (b.right - b.left) * dx, sy = (b.bottom - b.top) * dy;
        const float tx = (b.left + b.right - logical.left - logical.right) * dx;
        const float ty = (logical.top + logical.bottom - b.top - b.bottom) * dy;
        for (unsigned i = 0; i < 4; ++i) {
            p[0][i] = sx * p[0][i] + tx * p[3][i];
            p[1][i] = sy * p[1][i] + ty * p[3][i];
        }
    }

    // flat(canvas().m) puts z=0 just inside the far plane and z=1 in the middle.
    constexpr Projection canvas() const {
        if (!valid()) {
            return {};
        }
        const float dx = 2.f / (logical.right - logical.left);
        const float dy = 2.f / (logical.bottom - logical.top);
        return {{{dx, 0, 0, -1 - logical.left * dx},
                 {0, -dy, 0, 1 + logical.top * dy},
                 {0, 0, -0.5f, -1e-7f},
                 {0, 0, 0, 1}}};
    }
};

// Write four vertices from the top left clockwise. Pass vertices<N64Vertex>(4) to fill or texture,
// then draw(bank, material, pose, state, vertices, nullptr, 6). Use unlit, unculled materials.
constexpr bool fill(N64Vertex* v, Box b, std::uint32_t rgba, bool inclusive = true) {
    const int right = b.right + (inclusive ? 4 : 0), bottom = b.bottom + (inclusive ? 4 : 0);
    if (!v || b.left >= right || b.top >= bottom || right > 32767 || bottom > 32767) {
        return false;
    }
    for (unsigned i = 0; i < 4; ++i) {
        v[i] = {std::int16_t(i == 1 || i == 2 ? right : b.left),
                std::int16_t(i >= 2 ? bottom : b.top),
                1,
                0,
                0,
                0,
                {std::uint8_t(rgba >> 24), std::uint8_t(rgba >> 16), std::uint8_t(rgba >> 8),
                 std::uint8_t(rgba)}};
    }
    return true;
}

// Put this pixel state in the bank and select its index plus N64_MODES for depth rectangles.
constexpr N64Pixel depthPixel() {
    constexpr auto p = hand::unseen({native::Compare::Always, true});
    return {p.alphaTest, p.blend, p.depth, 0};
}
constexpr bool depth(N64Vertex* v, Box b) {
    if (!fill(v, b, 0)) {
        return false;
    }
    for (unsigned i = 0; i < 4; ++i) {
        v[i].z = 0;
    }
    return true;
}

struct Tile {
    std::int16_t s, t;                 // Signed 10.5 texels, measured from the top left.
    std::int16_t ds = 1024, dt = 1024; // Signed 5.10 derivatives.
    bool flip = false;                 // S varies down, T across. Use negative steps for reversal.
    bool copy = false;                 // Four horizontal texels per clock, inclusive edges.
};

// Supply a material for this draw, with the desired combiner (texture alone in copy mode).
// Keep it alive until drawn(). The caller may batch quads with identical resulting materials.
constexpr bool texture(N64Vertex* v, Box b, Tile tile, N64Material& m, const native::Image& image) {
    if (image.widthLog2 < 3 || image.widthLog2 > 10 || image.heightLog2 < 3 || image.heightLog2 > 10 ||
        !fill(v, b, 0xffffffff, tile.copy)) {
        return false;
    }
    const int width = v[2].x - v[0].x, height = v[2].y - v[0].y;
    const int ds = tile.copy ? tile.ds >> 2 : tile.ds;
    const int s1 = tile.s + ((ds * (tile.flip ? height : width)) >> 7);
    const int t1 = tile.t + ((tile.dt * (tile.flip ? width : height)) >> 7);
    if (tile.copy) {
        m.flags |= N64_POINTS;
    }
    const int half = m.flags & N64_POINTS ? 0 : 16;
    const auto axis = [&](unsigned k, int first, int last, unsigned logSize) {
        // The far edge of a 1024-texel image is one unit beyond a signed 10.5 vertex.
        // Encode that span in the transform instead of narrowing an out-of-range endpoint.
        const bool wide = last < -32768 || last > 32767;
        const float scale = (k ? -1.f : 1.f) / (32u << logSize);
        m.uv[k] = scale * (wide ? last - first : 1);
        m.uv[k + 2] = float(k) + scale * (half + (wide ? first : 0));
        for (unsigned i = 0; i < 4; ++i) {
            const bool end = (bool(k) != tile.flip) ? i >= 2 : i == 1 || i == 2;
            (k ? v[i].t : v[i].s) = std::int16_t(wide ? int(end) : (end ? last : first));
        }
    };
    axis(0, tile.s, s1, image.widthLog2);
    axis(1, tile.t, t1, image.heightLog2);
    return true;
}

} // namespace citrogx::n64::rect
#endif
