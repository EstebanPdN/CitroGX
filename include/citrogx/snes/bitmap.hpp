// Indexed planes for CPU-built OBJ, HUD and text layers. The caller owns the
// storage. Use disjoint input and output buffers. Coordinates start at the
// upper left. A completely clipped operation succeeds without writing.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <span>

namespace citrogx::snes {

struct Bitmap {
    std::span<std::uint8_t> pixels;
    unsigned width, height, pitch; // Pitch in bytes. Up to 65535 per dimension.
    constexpr bool valid() const {
        return width && height && width <= pitch && pitch <= 65535 && height <= 65535 &&
               pixels.size() >= (height - 1) * pitch + width;
    }
};

struct BitmapRect {
    int x, y;
    unsigned width, height;
};

namespace bitmap_detail {
constexpr BitmapRect clip(Bitmap dst, BitmapRect r) {
    const auto edge = [](int start, unsigned length, unsigned limit) {
        return int(std::clamp<std::int64_t>(std::int64_t(start) + length, 0, limit));
    };
    const int x = edge(r.x, 0, dst.width), y = edge(r.y, 0, dst.height);
    return {x, y, unsigned(edge(r.x, r.width, dst.width) - x),
            unsigned(edge(r.y, r.height, dst.height) - y)};
}
} // namespace bitmap_detail

constexpr bool clearRect(Bitmap dst, BitmapRect r, std::uint8_t color = 0) {
    if (!dst.valid()) {
        return false;
    }
    const auto area = bitmap_detail::clip(dst, r);
    if (area.width) {
        for (unsigned i = 0; i < area.height; ++i) {
            std::fill_n(dst.pixels.data() + (area.y + i) * dst.pitch + area.x, area.width, color);
        }
    }
    return true;
}

// Nearest source index floor(x * sourceWidth / displayWidth). Clipping
// preserves the original sampling phase. The inner loop uses no division.
constexpr bool scaleObject(Bitmap dst, BitmapRect box, std::span<const std::uint8_t> src,
                           unsigned width, unsigned height, bool flipX = false, bool flipY = false,
                           bool transparentZero = true) {
    if (!dst.valid() || !width || !height || width > 65535 || height > 65535 ||
        src.size() < width * height || !box.width || !box.height || box.width > 65535 ||
        box.height > 65535) {
        return false;
    }
    const auto area = bitmap_detail::clip(dst, box);
    if (!area.width || !area.height) {
        return true;
    }
    const unsigned start = (area.x - box.x) * width, step = width / box.width,
                   remainder = width % box.width;
    const unsigned u0 = start / box.width, phase = start % box.width;
    for (unsigned row = 0; row < area.height; ++row) {
        unsigned v = ((area.y - box.y + row) * height) / box.height;
        if (flipY) {
            v = height - 1 - v;
        }
        auto* out = dst.pixels.data() + (area.y + row) * dst.pitch + area.x;
        unsigned u = u0, error = phase;
        for (unsigned col = 0; col < area.width; ++col) {
            auto ink = src[v * width + (flipX ? width - 1 - u : u)];
            if (ink || !transparentZero) {
                out[col] = ink;
            }
            u += step;
            error += remainder;
            if (error >= box.width) {
                ++u;
                error -= box.width;
            }
        }
    }
    return true;
}

struct Glyph {
    std::span<const std::uint16_t> rows; // Bit 15 is the leftmost pixel.
    unsigned width, advance;             // An empty span can advance over a space.
};

struct TextCursor {
    int x, y;
    std::size_t next{};
};

constexpr bool drawGlyph(Bitmap dst, int x, int y, Glyph g, std::uint8_t ink) {
    if (!dst.valid() || g.width > 16 || g.rows.size() > 65535) {
        return false;
    }
    const auto area = bitmap_detail::clip(dst, {x, y, g.width, unsigned(g.rows.size())});
    if (!area.width) {
        return true;
    }
    for (unsigned row = 0; row < area.height; ++row) {
        const auto bits = g.rows[area.y - y + row];
        auto* output = dst.pixels.data() + (area.y + row) * dst.pitch + area.x;
        for (unsigned col = 0; col < area.width; ++col) {
            if (bits & (0x8000u >> (area.x - x + col))) {
                output[col] = ink;
            }
        }
    }
    return true;
}

// Pass the same resolved strip each tick. The cursor advances once per
// glyph, including spaces and clipped glyphs. On error it stays at the
// failed glyph. The application controls line layout and reveal timing.
constexpr bool drawStrip(Bitmap dst, std::span<const Glyph> strip, TextCursor& cursor, unsigned count,
                         std::uint8_t ink) {
    if (!dst.valid() || cursor.next > strip.size()) {
        return false;
    }
    while (count && cursor.next < strip.size()) {
        const auto& g = strip[cursor.next];
        if (g.advance > 65535 || cursor.x > INT32_MAX - int(g.advance) ||
            !drawGlyph(dst, cursor.x, cursor.y, g, ink)) {
            return false;
        }
        cursor.x += int(g.advance);
        ++cursor.next;
        --count;
    }
    return true;
}

// Truncated percentage in the port's 16-bit register. A zero divisor
// returns the all-ones sentinel. Resolve it before drawing the meter.
constexpr std::uint16_t wordPercent(std::uint16_t value, std::uint16_t total) {
    return total ? std::uint16_t(100u * value / total) : std::uint16_t{0xffff};
}

// Repaint both parts, including the unfilled tail when the meter shrinks.
constexpr bool fillBar(Bitmap dst, BitmapRect box, unsigned percent, std::uint8_t ink,
                       std::uint8_t background = 0) {
    if (box.width > 65535 || !clearRect(dst, box, background)) {
        return false;
    }
    box.width = box.width * std::min(100u, percent) / 100;
    return clearRect(dst, box, ink);
}

// Map the visible hemisphere to a 64x32 cell. The first and second
// rows of a rotation select U and V. The caller owns texture decoding,
// light, shading and palette assignment. Supply normalized matrix rows.
// The raster is clipped in destination space. The callback receives only
// visible pixels and returns one palette index for each.
template <class Shade>
bool drawSphere(Bitmap dst, std::int16_t cx, std::int16_t cy, unsigned radius,
                const std::array<float, 6>& rotation, Shade&& shade) {
    if (!dst.valid() || !radius || radius > 1024) {
        return false;
    }
    for (float c : rotation) {
        if (!(c >= -1.f && c <= 1.f)) {
            return false;
        }
    }
    const int r = int(radius);
    const auto box = bitmap_detail::clip(dst, {cx - r, cy - r, 2 * radius + 1, 2 * radius + 1});
    const float step = 1.f / r;
    const auto coord = [&](int row, float x, float y, float z) {
        const auto a = rotation.data() + 3 * row;
        return unsigned(int(std::floor(16.f + 32.f * (x * a[0] + y * a[1] + z * a[2]))));
    };
    for (unsigned j = 0; j < box.height; ++j) {
        const int y = box.y + int(j), dy = cy - y;
        for (unsigned i = 0; i < box.width; ++i) {
            const int x = box.x + int(i), dx = x - cx;
            const int zz = r * r - dx * dx - dy * dy;
            if (zz < 0) {
                continue;
            }
            const float nx = dx * step, ny = dy * step, nz = std::sqrt(float(zz)) * step;
            dst.pixels[y * dst.pitch + x] =
                shade(coord(0, nx, ny, nz) & 63, coord(1, nx, ny, nz) & 31, nx, ny, nz);
        }
    }
    return true;
}

// Export complete 8x8 characters as SNES plane pairs. Column-major order
// matches Super FX bitmap layouts. A narrower encoding keeps the low bits.
constexpr bool writePlanar(std::span<std::uint8_t> out, Bitmap src, unsigned bpp,
                           bool columnMajor = true) {
    if (!src.valid() || (src.width | src.height) % 8 || (bpp != 2 && bpp != 4 && bpp != 8) ||
        out.size() < src.width * src.height / 8 * bpp) {
        return false;
    }
    const unsigned columns = src.width / 8, rows = src.height / 8;
    for (unsigned y = 0; y < src.height; ++y) {
        for (unsigned x = 0; x < src.width; x += 8) {
            const unsigned tile = columnMajor ? (x / 8) * rows + y / 8 : (y / 8) * columns + x / 8;
            auto* dest = out.data() + tile * 8 * bpp + 2 * (y % 8);
            const auto* pixels = src.pixels.data() + y * src.pitch + x;
            for (unsigned plane = 0; plane < bpp; ++plane) {
                unsigned bits = 0;
                for (unsigned i = 0; i < 8; ++i) {
                    bits = (bits << 1) | ((pixels[i] >> plane) & 1);
                }
                dest[(plane / 2) * 16 + plane % 2] = std::uint8_t(bits);
            }
        }
    }
    return true;
}
} // namespace citrogx::snes
