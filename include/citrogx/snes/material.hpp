#pragma once
#include "citrogx/snes/spans.hpp"
#include "citrogx/snes/tiles.hpp"
#include <array>

namespace citrogx::snes {
// Texture RGBA words and vertex bytes have opposite byte orders on ARM11.
constexpr std::uint32_t vertexColor(std::uint32_t rgba) {
    return ((rgba & 255) << 24) | ((rgba & 0xff00) << 8) | ((rgba >> 8) & 0xff00) | (rgba >> 24);
}

// Use centered color bins when the final display transfer truncates to
// RGB565. This keeps interpolation away from quantization boundaries.
constexpr std::uint32_t center565(std::uint32_t rgba) {
    return (rgba & 0xf8fcf8ffu) | 0x04020400u;
}

struct SpanPalette {
    // Tiled 16x16 texture for unit 0. Put the whole object in GPU-readable memory.
    std::array<std::uint32_t, 256> pixels{};
    constexpr void update(std::span<const std::uint16_t, 256> cgram, unsigned brightness = 15,
                          bool rgb565 = true, bool eraseZero = true) {
        for (unsigned i = 0; i < 256; ++i) {
            auto color = bgr555(cgram[i], brightness);
            if (rgb565) {
                color = center565(color);
            }
            if (eraseZero && !i) {
                color &= 0xffffff00u;
            }
            pixels[native::texelIndex(i & 15, i >> 4, 16)] = color;
        }
    }
    constexpr SpanPaint paint(std::uint8_t even, std::uint8_t odd, unsigned cell = 1,
                              float disparity = 0) const {
        return {vertexColor(pixels[native::texelIndex(even & 15, even >> 4, 16)]),
                ((odd & 15) + 0.5f) / 16, 1 - ((odd >> 4) + 0.5f) / 16, cell, disparity};
    }
    QuadTexture image() const { return {pixels.data(), 16, 16}; }
};

// Unit 1 repeats an 8x8 all-channel mask. Use replacement on the intermediate
// target so a transparent palette entry erases an earlier opaque surface.
constexpr void checker(std::span<std::uint32_t, 64> out) {
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            out[native::texelIndex(x, y, 8)] = ((x ^ y) & 1) ? 0xffffffffu : 0;
        }
    }
}
} // namespace citrogx::snes
