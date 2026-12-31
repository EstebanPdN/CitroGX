// Plan an ordered layer from an already decoded, unscrolled texture.
// A scroll changes only the vertices. No per-frame pixel copy is needed.
#pragma once
#include "citrogx/quads.hpp"
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>

namespace citrogx::snes {

// This order puts a projected world between the low and high background
// planes. The application can insert OBJ passes at other priority boundaries.
enum class Plane { BG3Low, BG3High, BG2Low, World, BG2High, Overlay };
constexpr std::array<Plane, 6> worldOrder(bool highBG3) {
    using enum Plane;
    if (highBG3) {
        return {BG3Low, BG2Low, World, BG2High, BG3High, Overlay};
    }
    return {BG3Low, BG3High, BG2Low, World, BG2High, Overlay};
}

// The phase is a fraction in 1/256 steps. Choose the shorter path around
// the map. Use the current value directly for a cut or a page selection.
template <unsigned Bits> constexpr unsigned scrollAt(int previous, int current, unsigned phase) {
    static_assert(Bits >= 1 && Bits <= 16);
    constexpr unsigned period = 1u << Bits, mask = period - 1;
    const unsigned distance = (unsigned(current) - unsigned(previous)) & mask;
    const int delta = distance >= period / 2 ? int(distance) - int(period) : int(distance);
    int product = delta * int(std::min(256u, phase));
    return (unsigned(previous) + unsigned((product + (product < 0 ? -128 : 128)) / 256)) & mask;
}

struct ScanRow {
    std::int16_t x{}, y{}; // Offset from the layer-local output coordinates.
    constexpr bool operator==(const ScanRow&) const = default;
};
struct Layer {
    QuadRect dst;           // Logical screen pixels.
    unsigned width, height; // Power-of-two texture dimensions.
    ScanRow scroll{};
    // One replacement scroll per destination row, for HDMA and IRQ effects.
    std::span<const ScanRow> rows{};
    // One extra vertical displacement per column. Leave empty for flat layers.
    std::span<const std::int16_t> columns{};
    float disparity{};
};

namespace layer_detail {
constexpr bool dimension(unsigned n) {
    return n >= 8 && n <= 1024 && !(n & (n - 1));
}
inline bool valid(const Layer& l) {
    return dimension(l.width) && dimension(l.height) && l.dst.width && l.dst.height &&
           l.dst.width <= 1024 && l.dst.height <= 1024 && l.dst.x <= 1024 - l.dst.width &&
           l.dst.y <= 1024 - l.dst.height && (l.rows.empty() || l.rows.size() == l.dst.height) &&
           (l.columns.empty() || l.columns.size() == l.dst.width);
}
} // namespace layer_detail

// Emit source and destination rectangles of equal size. Merge matching
// scroll values, splitting at every texture wrap. False from emit stops
// planning. The caller owns the prefix already emitted.
template <class Emit> bool scanBands(const Layer& l, Emit&& emit) {
    if (!layer_detail::valid(l)) {
        return false;
    }
    for (unsigned y = 0; y < l.dst.height;) {
        const auto scroll = l.rows.empty() ? l.scroll : l.rows[y];
        unsigned end = l.dst.height;
        if (!l.rows.empty()) {
            end = y + 1;
            while (end < l.dst.height && l.rows[end] == scroll) {
                ++end;
            }
        }
        for (unsigned x = 0; x < l.dst.width;) {
            const int offset = l.columns.empty() ? 0 : l.columns[x];
            const unsigned u = (x + unsigned(scroll.x)) & (l.width - 1);
            unsigned w = std::min(l.width - u, l.dst.width - x);
            if (!l.columns.empty()) {
                unsigned n = 1;
                while (n < w && l.columns[x + n] == offset) {
                    ++n;
                }
                w = n;
            }
            for (unsigned top = y; top < end;) {
                const unsigned v = (top + unsigned(scroll.y + offset)) & (l.height - 1);
                const unsigned h = std::min(end - top, l.height - v);
                if (!emit(QuadRect{l.dst.x + x, l.dst.y + top, w, h}, QuadRect{u, v, w, h})) {
                    return false;
                }
                top += h;
            }
            x += w;
        }
        y = end;
    }
    return true;
}

// A caller can use this function for individual atlas cells and scaled OBJ
// rectangles. Coordinates in both rectangles start at the top left.
inline bool imageQuad(std::span<QuadVertex> out, QuadRect dst, QuadRect src, unsigned width,
                      unsigned height, bool flipX = false, bool flipY = false, float disparity = 0) {
    if (out.size() < 4 || !layer_detail::dimension(width) || !layer_detail::dimension(height) ||
        !src.width || src.width > width || src.x > width - src.width || !src.height ||
        src.height > height || src.y > height - src.height || !dst.width || dst.width > 1024 ||
        dst.x > 1024 - dst.width || !dst.height || dst.height > 1024 || dst.y > 1024 - dst.height) {
        return false;
    }
    float u0 = float(src.x) / width, u1 = float(src.x + src.width) / width;
    float v0 = 1 - float(src.y) / height, v1 = 1 - float(src.y + src.height) / height;
    if (flipX) {
        std::swap(u0, u1);
    }
    if (flipY) {
        std::swap(v0, v1);
    }
    const float x = dst.x, y = dst.y, r = dst.x + dst.width, b = dst.y + dst.height;
    out[0] = {{x, y, disparity}, {u0, v0}, {}, 0};
    out[1] = {{r, y, disparity}, {u1, v0}, {}, 0};
    out[2] = {{x, b, disparity}, {u0, v1}, {}, 0};
    out[3] = {{r, b, disparity}, {u1, v1}, {}, 0};
    return true;
}

// Check the complete budget before reserving a contiguous batch. Keep the
// input tables stable through both passes. Discard a picture on draw failure.
inline bool drawLayer(QuadList& list, const QuadView& view, const QuadTexture& texture,
                      const Layer& layer) {
    if (!texture.data || layer.width != texture.width || layer.height != texture.height) {
        return false;
    }
    unsigned count = 0;
    const unsigned room = list.available();
    if (!scanBands(layer, [&](QuadRect, QuadRect) { return ++count <= room; })) {
        return false;
    }
    const auto first = list.used();
    auto* p = list.reserve(count);
    if (!p) {
        return false;
    }
    if (!scanBands(layer, [&](QuadRect dst, QuadRect src) {
            if (!imageQuad({p, 4}, dst, src, layer.width, layer.height, false, false,
                           layer.disparity)) {
                return false;
            }
            p += 4;
            return true;
        })) {
        return false;
    }
    return list.draw(view, first, count, &texture);
}

// Full-resolution images use a 400x240 pass. The 4:3 path crops 256x224
// centered pixels and calls the two-pass sampler after layer composition.
inline bool crop4x3(QuadList& list, const QuadView& lcd, const QuadTexture& source,
                    const QuadTexture& scratch) {
    if (!lcd.rotated || lcd.width != 240 || lcd.height != 400 || source.width < 400 ||
        source.height < 240) {
        return false;
    }
    return list.nearest(lcd, {40, 0, 320, 240}, source, {72, 8, 256, 224}, scratch);
}

} // namespace citrogx::snes
