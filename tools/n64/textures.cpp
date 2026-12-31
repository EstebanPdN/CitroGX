// Decode cartridge-order texels and prepare tiled images and sampling transforms.
#include "detail.hpp"
#include <algorithm>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace fast3d {
using citrogx::native::Image;
using citrogx::native::PixelFormat;
using detail::bits;
using detail::keyOf;

std::vector<u32> Converter::decode(Address from, Address palette, Format format, Size size,
                                   unsigned width, unsigned height, unsigned rowBytes) const {
    if (!width || !height || width > 1024 || height > 1024 || size > Bits32 ||
        rowBytes < ((width * (4u << size) + 7) / 8)) {
        throw std::invalid_argument("invalid image dimensions or row pitch");
    }
    if (format == YUV || format > I || (format == CI && !palette)) {
        throw std::invalid_argument("unsupported texture format or missing palette");
    }
    // A right-hand subrectangle may end at the last byte of the source.
    const auto lastRow = (width * (4u << size) + 7) / 8;
    const u8* p = source_.bytes(from, std::size_t(rowBytes) * (height - 1) + lastRow);
    std::array<Address, 256> colors{};
    if (format == CI) {
        for (unsigned i = 0; i < colors.size(); ++i) {
            colors[i] = palette + 2 * i;
        }
    }
    return decodePixels(p, colors.data(), false, format, size, width, height, rowBytes);
}

std::vector<u32> Converter::decodePixels(const u8* p, const Address* palette, bool intensityAlpha,
                                         Format format, Size size, unsigned width, unsigned height,
                                         unsigned rowBytes) const {
    const bool supported = (format == RGBA && (size == Bits16 || size == Bits32)) ||
                           ((format == I || format == CI) && size <= Bits8) ||
                           (format == IA && size <= Bits16);
    if (!supported || !p) {
        throw std::invalid_argument("unsupported texel layout");
    }
    // Resolve only palette entries selected by this image. A port can store
    // short palettes and can update individual colors between two draws.
    std::bitset<256> read;
    std::array<u32, 256> colors{};
    std::vector<u32> out(std::size_t(width) * height);
    const auto rgba = [](unsigned r, unsigned g, unsigned b, unsigned a) {
        return r | g << 8 | b << 16 | a << 24;
    };
    const auto wide = [](unsigned v, unsigned count) { // Repeat the bits to fill a byte.
        unsigned r = v << (8 - count);
        for (unsigned n = count; n < 8; n *= 2) {
            r |= r >> n;
        }
        return r & 255;
    };
    const auto five = [&](unsigned v) {
        return rgba(wide(v >> 11, 5), wide(v >> 6 & 31, 5), wide(v >> 1 & 31, 5), v & 1 ? 255 : 0);
    };
    for (unsigned y = 0; y < height; ++y) {
        const u8* row = p + std::size_t(y) * rowBytes;
        for (unsigned x = 0; x < width; ++x) {
            const unsigned four = row[x / 2] >> (x & 1 ? 0 : 4) & 15,
                           eight = size == Bits8 ? row[x] : 0;
            const unsigned sixteen = size == Bits16 ? row[2 * x] << 8 | row[2 * x + 1] : 0;
            u32& to = out[std::size_t(y) * width + x];
            switch (format) {
            case RGBA:
                to = size == Bits32 ? rgba(row[4 * x], row[4 * x + 1], row[4 * x + 2], row[4 * x + 3])
                                    : five(sixteen);
                break;
            case CI: {
                const unsigned n = size == Bits4 ? four : eight;
                if (!read[n]) {
                    if (!palette[n]) {
                        throw std::invalid_argument("uninitialized palette entry");
                    }
                    const u8* entry = source_.bytes(palette[n], 2);
                    colors[n] = intensityAlpha ? rgba(entry[0], entry[0], entry[0], entry[1])
                                               : five(entry[0] << 8 | entry[1]);
                    read.set(n);
                }
                to = colors[n];
                break;
            }
            case IA: {
                unsigned i, a;
                if (size == Bits4) {
                    i = (four >> 1) << 5 | (four >> 1) << 2 | four >> 2, a = four & 1 ? 255 : 0;
                } else if (size == Bits8) {
                    i = wide(eight >> 4, 4), a = wide(eight & 15, 4);
                } else {
                    i = sixteen >> 8, a = sixteen & 255;
                }
                to = rgba(i, i, i, a);
                break;
            }
            default: {
                const unsigned i = size == Bits4 ? wide(four, 4) : eight;
                to = rgba(i, i, i, i);
                break;
            }
            }
        }
    }
    return out;
}

// Store texels in tiles of 8 by 8, with row 0 of the source at t = 0. The GPU has t = 0 at the last
// row in memory. Repeat the edge to fill a size that is not a power of two.
unsigned Converter::picture(const std::vector<u32>& rgba, unsigned width, unsigned height,
                            Format format, Size size, const std::string& name) {
    return store(encode(rgba, width, height, format, size, name));
}

Converter::Picture Converter::encode(const std::vector<u32>& rgba, unsigned width, unsigned height,
                                     Format format, Size size, const std::string& name) {
    if (!width || !height || width > 1024 || height > 1024 ||
        rgba.size() != std::size_t(width) * height) {
        throw std::invalid_argument("invalid picture dimensions");
    }
    unsigned wide = 3, high = 3;
    while ((1u << wide) < width) {
        ++wide;
    }
    while ((1u << high) < height) {
        ++high;
    }
    const PixelFormat to = format == RGBA || format == CI
                               ? (size == Bits32 ? PixelFormat::RGBA8 : PixelFormat::RGBA5551)
                           : format == IA  ? (size == Bits8 ? PixelFormat::LA4 : PixelFormat::LA8)
                           : size == Bits4 ? PixelFormat::L4
                                           : PixelFormat::L8;
    const unsigned w = 1u << wide, h = 1u << high, depth = citrogx::native::bitsPerPixel(to);
    Picture p;
    p.pixels.assign(w * h * depth / 8, 0);
    u8 least = 255;
    bool smooth = false;
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            const u32 c = rgba[std::size_t(std::min(y, height - 1)) * width + std::min(x, width - 1)];
            const u8 r = u8(c), g = u8(c >> 8), b = u8(c >> 16), a = u8(c >> 24);
            least = std::min(least, a);
            smooth |= a && a != 255;
            const unsigned at = citrogx::native::texelIndex(x, h - 1 - y, w);
            u8* q = p.pixels.data() + at * depth / 8;
            switch (to) {
            case PixelFormat::RGBA8:
                q[0] = a, q[1] = b, q[2] = g, q[3] = r;
                break;
            case PixelFormat::RGBA5551: {
                const u16 v = u16((r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | a >> 7);
                q[0] = u8(v), q[1] = u8(v >> 8);
                break;
            }
            case PixelFormat::LA8:
                q[0] = a, q[1] = r;
                break;
            case PixelFormat::LA4:
                q[0] = u8((r & 0xF0) | a >> 4);
                break;
            case PixelFormat::L8:
                q[0] = r;
                break;
            default:
                q[0] = u8(at & 1 ? (q[0] & 0x0F) | (r & 0xF0) : (q[0] & 0xF0) | r >> 4);
                break;
            }
        }
    }
    Image& t = p.image;
    t.format = to;
    t.alpha = u8(least == 255 ? 0 : smooth ? 2 : 1);
    t.width = u16(width), t.height = u16(height);
    t.wrapS = t.wrapT = 1;
    t.widthLog2 = u8(wide), t.heightLog2 = u8(high);
    t.dataSize = u32(p.pixels.size());
    t.minFilter = t.magFilter = 1;
    t.levels = 1;
    p.name = name;
    return p;
}

unsigned Converter::store(Picture&& p) {
    std::string key = keyOf(p.image);
    key.append(p.pixels.begin(), p.pixels.end());
    const auto [at, fresh] = pictureNumbers_.try_emplace(std::move(key), unsigned(pictures_.size()));
    if (fresh) {
        pictures_.push_back(std::move(p));
    }
    return at->second;
}

unsigned Converter::image(Address pixels, Format format, Size size, unsigned width, unsigned height,
                          Address palette) {
    if (size > Bits32) {
        throw std::invalid_argument("invalid texture size");
    }
    const unsigned row = size == Bits4 ? (width + 1) / 2 : width << (size - 1);
    return picture(decode(pixels, palette, format, size, width, height, row), width, height, format,
                   size, source_.name(pixels));
}

bool Converter::samplerOf(const State& s, unsigned number, const Corner& corner, const List& out,
                          Sampler& to, Picture* pending) {
    const Tile& t = s.tiles[number & 7];
    const auto found = s.memory.find(t.memory);
    const unsigned startByte = t.memory * 8;
    const bool block = s.initialized[startByte] && (found == s.memory.end() || !found->second.tile);
    if (!block && (found == s.memory.end() || !found->second.from)) {
        warn(out, "a triangle uses a texture that the list did not load");
        return false;
    }
    const Load load = found == s.memory.end() ? Load{} : found->second;
    const auto format = Format(t.format);
    const auto size = Size(t.size);
    unsigned rowBytes = t.line * 8u * (size == Bits32 ? 2 : 1);
    Address from = load.from;
    if (block && !from) {
        const auto next = s.memory.upper_bound(t.memory);
        if (next != s.memory.begin()) {
            from = std::prev(next)->second.from;
        }
    }
    unsigned rows;
    if (load.tile) {
        if (load.right < load.left || load.bottom < load.top ||
            (load.size == Bits4 && ((load.left >> 2) & 1))) {
            warn(out, "invalid or unaligned tile origin");
            return false;
        }
        const unsigned source =
            load.size == Bits4 ? (load.width + 1) / 2 : load.width << (load.size - 1);
        from += std::size_t(load.top >> 2) * source +
                (load.size == Bits4 ? (load.left >> 2) / 2 : (load.left >> 2) << (load.size - 1));
        rowBytes = source;
        rows = (load.bottom >> 2) - (load.top >> 2) + 1;
    } else {
        if (!rowBytes) {
            warn(out, "a tile has no line size");
            return false;
        }
        rows = block ? unsigned(s.texels.size() - startByte) / rowBytes : load.bytes / rowBytes;
    }
    // A tile load counts texels of its own size. Four-bit images load as eight-bit ones.
    const unsigned stored = load.tile
                                ? ((load.right >> 2) - (load.left >> 2) + 1) * (4u << load.size) / (4u << size)
                                : (size == Bits4 ? rowBytes * 2 : rowBytes >> (size - 1));
    const unsigned tileSize[2]{(t.right - t.left) / 4u + 1, (t.bottom - t.top) / 4u + 1};
    const unsigned have[2]{stored, rows}, mask[2]{t.maskS, t.maskT}, mode[2]{t.modeS, t.modeT},
        shift[2]{t.shiftS, t.shiftT}, start[2]{t.left, t.top};
    unsigned wanted[2], used[2];
    u8 wrap[2];
    bool repeats[2]{};
    for (unsigned k = 0; k < 2; ++k) {
        const unsigned period = mask[k] ? 1u << mask[k] : 0;
        const bool clamps = !period || mode[k] & 2;
        if (!clamps) {
            wanted[k] = period, wrap[k] = mode[k] & 1 ? 2 : 1;
        } else {
            wanted[k] = tileSize[k], wrap[k] = 0;
            repeats[k] = period && tileSize[k] > period; // The image repeats, then stops at an edge.
        }
        if (wanted[k] > 1024) {
            warn(out, "a tile is larger than 1,024 texels");
            return false;
        }
        const unsigned needs = period && period < wanted[k] ? period : wanted[k];
        if (needs > have[k] || !have[k]) {
            std::ostringstream text;
            text << "a tile reads " << needs << " texels of " << have[k] << (k ? " rows" : " columns");
            warn(out, text.str());
            return false;
        }
        used[k] = needs;
    }
    // The GPU has no images below eight texels. Store more than one period of a small one.
    const unsigned small[2]{wrap[0] ? wanted[0] : 0, wrap[1] ? wanted[1] : 0};
    const bool turns[2]{wrap[0] == 2, wrap[1] == 2};
    for (unsigned k = 0; k < 2; ++k) {
        if (small[k] && small[k] < 8) {
            wanted[k] = 8, wrap[k] = 1;
        }
    }
    const unsigned across = used[0];
    const auto bytes = (across * (4u << size) + 7) / 8;
    if (bytes > rowBytes) {
        warn(out, "texture width exceeds row stride");
        return false;
    }
    std::vector<u8> rowsInOrder;
    if (block) {
        // A load without a line step keeps the halves of each odd row exchanged, as the game stored them.
        const unsigned half = size == Bits32 ? 8 : 4;
        rowsInOrder.resize(std::size_t(rowBytes) * used[1]);
        for (unsigned y = 0; y < used[1]; ++y) {
            const unsigned row = startByte + y * rowBytes;
            for (unsigned x = 0; x < bytes; ++x) {
                const unsigned at = row + (y & 1 && s.exchanged[row + x] ? x ^ half : x);
                if (at >= s.texels.size() || !s.initialized[at]) {
                    warn(out, "tile uses uninitialized texture memory");
                    return false;
                }
                rowsInOrder[std::size_t(y) * rowBytes + x] = s.texels[at];
            }
        }
    }
    const u8* data = block ? rowsInOrder.data()
                           : source_.bytes(from, std::size_t(rowBytes) * (used[1] - 1) + bytes);
    const Address* colors = s.palette.data() + (size == Bits4 ? 16 * t.palette : 0);
    const bool iaPalette = bits(s.modeHigh, 14, 2) == 3;
    const auto texels = decodePixels(data, colors, iaPalette, format, size, across, used[1], rowBytes);
    std::vector<u32> tile(std::size_t(wanted[0]) * wanted[1]);
    const auto place = [&](unsigned at, unsigned k) {
        if (small[k] && small[k] < 8) {
            const unsigned turn = at / small[k];
            at %= small[k];
            if (turns[k] && turn & 1) {
                at = small[k] - 1 - at;
            }
        }
        const unsigned period = mask[k] ? 1u << mask[k] : 0;
        if (repeats[k]) {
            const unsigned turn = at / period;
            at %= period;
            if (mode[k] & 1 && turn & 1) {
                at = period - 1 - at;
            }
        }
        return std::min(at, used[k] - 1);
    };
    for (unsigned y = 0; y < wanted[1]; ++y) {
        for (unsigned x = 0; x < wanted[0]; ++x) {
            tile[std::size_t(y) * wanted[0] + x] =
                texels[std::size_t(place(y, 1)) * across + place(x, 0)];
        }
    }
    auto pixels = encode(tile, wanted[0], wanted[1], format == CI && iaPalette ? IA : format,
                         format == CI && iaPalette ? Bits16 : size, source_.name(from));
    if (pending) {
        *pending = std::move(pixels);
    } else {
        to.image = store(std::move(pixels));
    }
    const Image& image = pending ? pending->image : pictures_[to.image].image;
    to.grey = image.format == PixelFormat::L8 || image.format == PixelFormat::L4;
    to.points = bits(s.modeHigh, 12, 2) == 0;
    const bool reflects = corner.geometry & TextureGen;
    const u16 scale[2]{corner.scaleS, corner.scaleT};
    for (unsigned k = 0; k < 2; ++k) {
        const float texelsStored = float(1u << (k ? image.heightLog2 : image.widthLog2));
        const float turn = shift[k] <= 10 ? 1.f / float(1u << shift[k]) : float(1u << (16 - shift[k]));
        // Coordinates have five bits of fraction. The filter of the N64 has a texel at each integer.
        const float middle = to.points ? 0.f : 0.5f;
        const float first = float(start[k]) / 4.f;
        if (reflects) { // (normal + 1) / 4 * scale
            const float half = float(scale[k]) / 128.f * turn;
            to.scale[k] = half / texelsStored;
            to.offset[k] = (half - first + middle) / texelsStored;
        } else {
            to.scale[k] = float(scale[k]) / 65536.f / 32.f * turn / texelsStored;
            // The scale of 0xFFFF means one.
            if (scale[k] == 0xFFFF) {
                to.scale[k] = turn / 32.f / texelsStored;
            }
            to.offset[k] = (middle - first) / texelsStored;
        }
    }
    to.wrapS = wrap[0], to.wrapT = wrap[1];
    return true;
}

// Two identically mapped RGBA16 tiles, blended by LOD in cycle one. Keep the first tile
// intact. The second is authored at full resolution, but PICA level one has half the
// dimensions. Average each 2 x 2 footprint in 5-bit space with round-to-nearest.
bool Converter::pairedSampler(const State& s, const Corner& corner, const List& out, Sampler& to) {
    const auto h = s.combineHigh, l = s.combineLow;
    const bool lerp = bits(h, 20, 4) == 2 && bits(l, 28, 4) == 1 && bits(h, 15, 5) == 13 &&
                      bits(l, 15, 3) == 1 && bits(h, 12, 3) == 2 && bits(l, 12, 3) == 1 &&
                      bits(h, 9, 3) == 0 && bits(l, 9, 3) == 1;
    if (s.levels != 1 || s.tile >= 7 || bits(s.modeHigh, 20, 2) != 1 ||
        !lerp || bits(s.modeHigh, 17, 2)) {
        warn(out, "unsupported texture LOD or combiner");
        return false;
    }
    auto first = s.tiles[s.tile];
    const auto& second = s.tiles[s.tile + 1];
    if (first.memory == second.memory) {
        warn(out, "missing second texture LOD tile");
        return false;
    }
    first.memory = second.memory;
    if (first != second || first.format != RGBA || first.size != Bits16) {
        warn(out, "texture LOD needs two matching RGBA16 tiles");
        return false;
    }
    Picture base, detail;
    Sampler other{};
    if (!samplerOf(s, s.tile, corner, out, to, &base) ||
        !samplerOf(s, s.tile + 1, corner, out, other, &detail)) return false;
    Image& t = base.image;
    const unsigned w = t.width, hgt = t.height;
    if (w < 16 || hgt < 16 || w != (1u << t.widthLog2) || hgt != (1u << t.heightLog2) ||
        detail.image.width != w || detail.image.height != hgt || to.points) {
        warn(out, "texture LOD needs matching power-of-two tiles and linear filtering");
        return false;
    }
    const auto offset = base.pixels.size();
    base.pixels.resize(offset + w * hgt / 2);
    for (unsigned y = 0; y < hgt; y += 2) {
        for (unsigned x = 0; x < w; x += 2) {
            // The four children are consecutive in Morton order.
            unsigned r = 0, g = 0, b = 0, a = 0;
            const auto src = citrogx::native::texelIndex(x, y, w);
            for (unsigned i = 0; i < 4; ++i) {
                const auto* q = detail.pixels.data() + 2 * (src + i);
                const unsigned pixel = q[0] | (unsigned(q[1]) << 8);
                r += pixel >> 11;
                g += pixel >> 6 & 31;
                b += pixel >> 1 & 31;
                a += pixel & 1;
            }
            const auto dst = offset + 2 * citrogx::native::texelIndex(x / 2, y / 2, w / 2);
            const u16 pixel = u16(((r + 2) / 4 << 11) | ((g + 2) / 4 << 6) |
                                  ((b + 2) / 4 << 1) | (a >= 2));
            base.pixels[dst] = u8(pixel);
            base.pixels[dst + 1] = u8(pixel >> 8);
        }
    }
    t.alpha = std::max(t.alpha, detail.image.alpha);
    t.dataSize = u32(base.pixels.size());
    t.levels = 2;
    t.maxLevel = 8;
    t.minFilter = 5;
    t.flags |= citrogx::native::ImageBlended;
    to.image = store(std::move(base));
    return true;
}

} // namespace fast3d
