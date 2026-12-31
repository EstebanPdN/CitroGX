// Tiled image data and palette import. No device state, guest pointers or heap.
#ifndef CITROGX_GX_TEXTURE_HPP
#define CITROGX_GX_TEXTURE_HPP
#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace citrogx::gx::texture {
enum Format : unsigned { I4 = 0, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, CI4 = 8, CI8, CI14X2, CMPR = 14 };
enum PaletteFormat : unsigned { PaletteIA8, Palette565, Palette5A3 };
struct Tile {
    unsigned width, height, bytes;
};

constexpr Tile tile(unsigned format) {
    switch (format) {
    case I4:
    case CI4:
    case CMPR:
        return {8, 8, 32};
    case I8:
    case IA4:
    case CI8:
        return {8, 4, 32};
    case IA8:
    case RGB565:
    case RGB5A3:
    case CI14X2:
        return {4, 4, 32};
    case RGBA8:
        return {4, 4, 64};
    default:
        return {};
    }
}

// Include partial edge tiles. Zero indicates invalid dimensions or format.
constexpr unsigned levelBytes(unsigned w, unsigned h, unsigned format) {
    const auto t = tile(format);
    if (!w || !h || w > 1024 || h > 1024 || !t.bytes) {
        return 0;
    }
    return ((w + t.width - 1) / t.width) * ((h + t.height - 1) / t.height) * t.bytes;
}

constexpr unsigned mipBytes(unsigned w, unsigned h, unsigned format, unsigned levels) {
    unsigned total = 0;
    while (levels--) {
        const auto n = levelBytes(w, h, format);
        if (!n) {
            return 0;
        }
        total += n;
        if (w == 1 && h == 1) {
            break;
        }
        w = w > 1 ? w >> 1 : 1;
        h = h > 1 ? h >> 1 : 1;
    }
    return total;
}

struct Sampler {
    uint8_t wrapS, wrapT, minFilter, magFilter, minLod16, maxLod16, anisotropy, mip;
    int16_t bias32;
};
constexpr Sampler sampler(unsigned w, unsigned h, unsigned format, unsigned s, unsigned t, bool mip) {
    const bool indexed = format >= CI4 && format <= CI14X2;
    unsigned lod = 0;
    if (mip) {
        for (unsigned n = w > h ? w : h; n > 1; n >>= 1) {
            ++lod;
        }
    }
    return {uint8_t(s & 3),
            uint8_t(t & 3),
            uint8_t(mip ? (indexed ? 3 : 5) : 1),
            1,
            0,
            uint8_t(lod * 16),
            0,
            uint8_t(mip),
            0};
}
constexpr void setLod(Sampler& s, unsigned min, unsigned mag, float low, float high, float bias,
                      unsigned aniso) {
    const auto level = [](float v) { return uint8_t(!(v > 0) ? 0 : v > 10 ? 160 : v * 16); };
    s.minFilter = uint8_t(min);
    s.magFilter = mag == 1;
    s.minLod16 = level(low);
    s.maxLod16 = level(high);
    if (bias != bias) {
        bias = 0;
    }
    s.bias32 = int16_t((bias < -4 ? -4 : bias >= 3.99f ? 3.99f : bias) * 32);
    s.anisotropy = uint8_t(aniso & 3);
}

struct Color {
    uint8_t r, g, b, a;
};
static_assert(sizeof(Color) == 4);
constexpr Color grey(unsigned value, unsigned alpha) {
    return {uint8_t(value), uint8_t(value), uint8_t(value), uint8_t(alpha)};
}
constexpr Color paletteColor(unsigned v, unsigned format) {
    const auto five = [](unsigned n) {
        n &= 31;
        return uint8_t((n << 3) | (n >> 2));
    };
    if (format == PaletteIA8) {
        return grey(v & 255, v >> 8);
    }
    if (format == Palette565) {
        const unsigned g = (v >> 5) & 63;
        return {five(v >> 11), uint8_t((g << 2) | (g >> 4)), five(v), 255};
    }
    if (v & 0x8000) {
        return {five(v >> 10), five(v >> 5), five(v), 255};
    }
    const unsigned a = (v >> 12) & 7;
    return {uint8_t(((v >> 8) & 15) * 17), uint8_t(((v >> 4) & 15) * 17), uint8_t((v & 15) * 17),
            uint8_t((a << 5) | (a << 2) | (a >> 1))};
}

// Palette entries are host-endian words. Missing entries read as zero.
struct Palette {
    const uint16_t* words{};
    unsigned count{}, format{};
    Color get(unsigned i) const { return paletteColor(words && i < count ? words[i] : 0, format); }
};

namespace detail {
inline unsigned be16(const uint8_t* p) {
    return (unsigned(p[0]) << 8) | p[1];
}
inline void interpolated(const uint8_t* b, Color (&p)[4]) {
    const unsigned a = be16(b), d = be16(b + 2);
    p[0] = paletteColor(a, Palette565);
    p[1] = paletteColor(d, Palette565);
    const auto mix = [](Color x, Color y, unsigned k) {
        const auto c = [k](unsigned u, unsigned v) { return uint8_t((k * u + (8 - k) * v) >> 3); };
        return Color{c(x.r, y.r), c(x.g, y.g), c(x.b, y.b), 255};
    };
    p[2] = mix(p[0], p[1], a > d ? 5 : 4);
    p[3] = mix(p[0], p[1], a > d ? 3 : 4);
    if (a <= d) {
        p[3].a = 0;
    }
}

template <unsigned F>
inline void decodeTiles(const uint8_t* src, unsigned w, unsigned h, Palette palette, uint8_t* dst) {
    constexpr auto block = tile(F);
    constexpr unsigned entries = F == CI4 ? 16 : F == CI8 ? 256 : 0;
    Color expanded[entries ? entries : 1];
    const bool useTable = entries && w * h >= entries * 4;
    if constexpr (entries != 0) {
        if (useTable) {
            for (unsigned i = 0; i < entries; ++i) {
                expanded[i] = palette.get(i);
            }
        }
    }
    for (unsigned by = 0; by < h; by += block.height) {
        for (unsigned bx = 0; bx < w; bx += block.width, src += block.bytes) {
            Color colors[4][4];
            if constexpr (F == CMPR) {
                for (unsigned i = 0; i < 4; ++i) {
                    interpolated(src + 8 * i, colors[i]);
                }
            }
            for (unsigned y = 0; y < block.height && by + y < h; ++y) {
                uint8_t* row = dst + ((by + y) * w + bx) * 4;
                for (unsigned x = 0; x < block.width && bx + x < w; ++x) {
                    const unsigned k = y * block.width + x;
                    Color out{};
                    if constexpr (F == I4 || F == CI4) {
                        const unsigned i = (src[k / 2] >> (x & 1 ? 0 : 4)) & 15;
                        if constexpr (F == I4) {
                            out = grey(i * 17, i * 17);
                        } else {
                            out = useTable ? expanded[i] : palette.get(i);
                        }
                    } else if constexpr (F == CI8) {
                        out = useTable ? expanded[src[k]] : palette.get(src[k]);
                    } else if constexpr (F == CI14X2) {
                        out = palette.get(be16(src + 2 * k) & 0x3fff);
                    } else if constexpr (F == I8) {
                        out = grey(src[k], src[k]);
                    } else if constexpr (F == IA4) {
                        out = grey((src[k] & 15) * 17, (src[k] >> 4) * 17);
                    } else if constexpr (F == RGBA8) {
                        out = {src[2 * k + 1], src[32 + 2 * k], src[33 + 2 * k], src[2 * k]};
                    } else if constexpr (F == CMPR) {
                        const unsigned i = (y / 4) * 2 + x / 4;
                        const auto bits = src[8 * i + 4 + (y & 3)];
                        out = colors[i][(bits >> (6 - 2 * (x & 3))) & 3];
                    } else {
                        constexpr unsigned kind = F == IA8      ? PaletteIA8
                                                  : F == RGB565 ? Palette565
                                                                : Palette5A3;
                        out = paletteColor(be16(src + 2 * k), kind);
                    }
                    memcpy(row + 4 * x, &out, sizeof out);
                }
            }
        }
    }
}
} // namespace detail

// Source and destination must not overlap. Reject short buffers before writing.
inline bool decode(const uint8_t* src, size_t bytes, unsigned w, unsigned h, unsigned format,
                   Palette palette, uint8_t* dst, size_t capacity) {
    const auto need = levelBytes(w, h, format);
    if (!need || !src || !dst || bytes < need || capacity < 4 * w * h) {
        return false;
    }
    if (format >= CI4 && format <= CI14X2 &&
        (palette.format > Palette5A3 || (palette.count && !palette.words))) {
        return false;
    }
    switch (format) {
#define CGX_IMPORT(F)                                                                                  \
    case F:                                                                                            \
        detail::decodeTiles<F>(src, w, h, palette, dst);                                               \
        return true
        CGX_IMPORT(I4);
        CGX_IMPORT(I8);
        CGX_IMPORT(IA4);
        CGX_IMPORT(IA8);
        CGX_IMPORT(RGB565);
        CGX_IMPORT(RGB5A3);
        CGX_IMPORT(RGBA8);
        CGX_IMPORT(CI4);
        CGX_IMPORT(CI8);
        CGX_IMPORT(CI14X2);
        CGX_IMPORT(CMPR);
#undef CGX_IMPORT
    default:
        return false;
    }
}
} // namespace citrogx::gx::texture
#endif
