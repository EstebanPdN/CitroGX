// Convert RGBA bytes to a vertically flipped and padded 8x8 PICA layout.
#pragma once
#include <citrogx/native_format.h>
#include <cstring>
namespace citrogx::gx::texture {
namespace detail {
using u8 = std::uint8_t;
using u32 = std::uint32_t;
constexpr u8 mortonX[8] = {0, 1, 4, 5, 16, 17, 20, 21};
template <native::PixelFormat Format, class Pixel>
inline void tileImage(Pixel* dst, const u8* rgba, u32 source_w, u32 w, u32 h, u32 pw, u32 ph,
                      u32 shift) {
    static_assert(Format == native::PixelFormat::RGBA8 || Format == native::PixelFormat::LA8 ||
                  Format == native::PixelFormat::RGB565 || Format == native::PixelFormat::RGBA5551 ||
                  Format == native::PixelFormat::LA4 || Format == native::PixelFormat::RGBA4);
    for (u32 by = 0; by < ph; by += 8) {
        for (u32 bx = 0; bx < pw; bx += 8) {
            Pixel* tile = dst + by * pw + bx * 8;
            for (u32 y = 0; y < 8; y++) {
                const u32 iy = ph - 1 - by - y;
                const u32 row = mortonX[y] << 1;
                for (u32 x = 0; x < 8; x++) {
                    const u32 ix = bx + x;
                    u32 v = 0;
                    if (iy < h && ix < w) {
                        const u8* c = rgba + (((iy << shift) * source_w + (ix << shift)) * 4);
                        if constexpr (Format == native::PixelFormat::LA4) {
                            v = (c[0] & 0xf0) | (c[3] >> 4);
                        } else if constexpr (Format == native::PixelFormat::LA8) {
                            v = c[0] << 8 | c[3];
                        } else if constexpr (Format == native::PixelFormat::RGB565) {
                            v = (c[0] >> 3) << 11 | (c[1] >> 2) << 5 | (c[2] >> 3);
                        } else if constexpr (Format == native::PixelFormat::RGBA5551) {
                            v = (c[0] >> 3) << 11 | (c[1] >> 3) << 6 | (c[2] >> 3) << 1 | (c[3] >> 7);
                        } else if constexpr (Format == native::PixelFormat::RGBA4) {
                            v = (c[0] >> 4) << 12 | (c[1] >> 4) << 8 | (c[2] >> 4) << 4 | (c[3] >> 4);
                        } else {
                            v = (u32)c[0] << 24 | (u32)c[1] << 16 | (u32)c[2] << 8 | c[3];
                        }
                    }
                    tile[row | mortonX[x]] = (Pixel)v;
                }
            }
        }
    }
}

} // namespace detail

// Source bytes and destination pixels must be disjoint. Select the output
// layout at compile time, with a matching unsigned pixel type.
template <native::PixelFormat Format, class Pixel>
inline bool pack(Pixel* dst, std::size_t capacity, const std::uint8_t* rgba, std::size_t bytes,
                 unsigned w, unsigned h, unsigned pw, unsigned ph, unsigned shift = 0) {
    static_assert(sizeof(Pixel) * 8 == native::bitsPerPixel(Format));
    if (!dst || !rgba || !w || !h || w > 1024 || h > 1024 || shift > 10 || pw < 8 || ph < 8 ||
        pw > 1024 || ph > 1024 || (pw & (pw - 1)) || (ph & (ph - 1)) || (w >> shift) > pw ||
        (h >> shift) > ph || bytes < 4 * w * h || capacity < sizeof(Pixel) * pw * ph) {
        return false;
    }
    // A side never gets smaller than one texel, as in a mip chain.
    detail::tileImage<Format>(dst, rgba, w, w >> shift ? w >> shift : 1, h >> shift ? h >> shift : 1, pw,
                              ph, shift);
    return true;
}
} // namespace citrogx::gx::texture
