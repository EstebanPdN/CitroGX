#include "fast3d.hpp"
#include "citrogx/n64_combiner.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace fast3d {
namespace {

using citrogx::native::Image;
using citrogx::native::PixelFormat;

constexpr u32 bits(u64 word, unsigned at, unsigned count) {
    return u32(word >> at) & ((1u << count) - 1);
}

template <class T> std::string keyOf(const T& value) {
    return {reinterpret_cast<const char*>(&value), sizeof value};
}

// ---- Combiner ----

// One input of a combiner: (a - b) * c + d.
enum class Term : u8 {
    Zero,
    One,
    Combined,
    Texel0,
    Texel1,
    Primitive,
    Shade,
    Environment,
    CombinedAlpha,
    Texel0Alpha,
    Texel1Alpha,
    PrimitiveAlpha,
    ShadeAlpha,
    EnvironmentAlpha,
    Unknown
};
constexpr Term kCommon[6]{Term::Combined, Term::Texel0, Term::Texel1,
                          Term::Primitive, Term::Shade, Term::Environment};

Term colorA(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : n == 7 ? Term::Unknown : Term::Zero;
}
Term colorB(u32 n) {
    return n < 6 ? kCommon[n] : n < 8 ? Term::Unknown : Term::Zero;
}
Term colorC(u32 n) {
    constexpr Term more[]{Term::Unknown,      Term::CombinedAlpha, Term::Texel0Alpha,
                          Term::Texel1Alpha,  Term::PrimitiveAlpha, Term::ShadeAlpha,
                          Term::EnvironmentAlpha, Term::Zero, Term::Zero, Term::Unknown};
    return n < 6 ? kCommon[n] : n < 16 ? more[n - 6] : Term::Zero; // The level of detail is zero.
}
Term colorD(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : Term::Zero;
}
Term alphaTerm(u32 n) {
    return n < 6 ? kCommon[n] : n == 6 ? Term::One : Term::Zero;
}
Term alphaC(u32 n) {
    return n && n < 6 ? kCommon[n] : Term::Zero;
}

enum Function : u8 { Replace = 0, Multiply = 1, Add = 2, Mix = 4, Subtract = 5, MultiplyAdd = 8 };
struct Operation {
    Function function;
    Term a, b, c; // Mix gives a * c + b * (1 - c).
};
struct Equation {
    Term a, b, c, d;
};

std::vector<Operation> operations(Equation e) {
    using enum Term;
    if (e.a == e.b || e.c == Zero) {
        return {{Replace, e.d, e.d, e.d}};
    }
    if (e.b == Zero) {
        if (e.c == One) {
            return {e.d == Zero ? Operation{Replace, e.a, e.a, e.a} : Operation{Add, e.a, e.d, e.d}};
        }
        if (e.a == One) {
            return {e.d == Zero ? Operation{Replace, e.c, e.c, e.c} : Operation{Add, e.c, e.d, e.d}};
        }
        return {e.d == Zero ? Operation{Multiply, e.a, e.c, e.c} : Operation{MultiplyAdd, e.a, e.c, e.d}};
    }
    if (e.b == e.d) {
        return {{Mix, e.a, e.b, e.c}};
    }
    std::vector<Operation> out{{Subtract, e.a, e.b, e.b}};
    if (e.d != Zero) {
        out.push_back({MultiplyAdd, Combined, e.c, e.d});
    } else if (e.c != One) {
        out.push_back({Multiply, Combined, e.c, e.c});
    }
    return out;
}

struct Operand {
    u32 source, operand;
    u8 constant;
};
constexpr u32 kPrimary = 0, kUnit0 = 3, kUnit1 = 4, kConstant = 14, kPrevious = 15;

// Luminance images have no alpha for the GPU. The N64 uses their value as alpha.
Operand operandOf(Term t, bool alpha, bool grey) {
    const u32 whole = 0, single = alpha ? 0 : 2, red = alpha ? 2 : 4;
    switch (t) {
    case Term::One:
        return {kConstant, whole, N64_ONE};
    case Term::Combined:
        return {kPrevious, whole, N64_ZERO};
    case Term::CombinedAlpha:
        return {kPrevious, single, N64_ZERO};
    case Term::Texel0:
        return {kUnit0, alpha && grey ? red : whole, N64_ZERO};
    case Term::Texel1:
        return {kUnit1, alpha && grey ? red : whole, N64_ZERO};
    case Term::Texel0Alpha:
        return {kUnit0, grey ? red : single, N64_ZERO};
    case Term::Texel1Alpha:
        return {kUnit1, grey ? red : single, N64_ZERO};
    case Term::Primitive:
        return {kConstant, whole, N64_PRIMITIVE};
    case Term::PrimitiveAlpha:
        return {kConstant, whole, u8(alpha ? N64_PRIMITIVE : N64_PRIMITIVE_ALPHA)};
    case Term::Environment:
        return {kConstant, whole, N64_ENVIRONMENT};
    case Term::EnvironmentAlpha:
        return {kConstant, whole, u8(alpha ? N64_ENVIRONMENT : N64_ENVIRONMENT_ALPHA)};
    case Term::Shade:
        return {kPrimary, whole, N64_ZERO};
    case Term::ShadeAlpha:
        return {kPrimary, single, N64_ZERO};
    default:
        return {kConstant, whole, N64_ZERO};
    }
}
bool usesConstant(Term t) {
    return operandOf(t, false, false).source == kConstant;
}

struct Stage {
    u32 source{}, operand{}, function{};
    u8 color{}, alpha{};
};

} // namespace

void Converter::warn(const List& at, const std::string& text) {
    ++warnings_[source_.name(at.from) + ": " + text];
}

unsigned Converter::combinerOf(const State& s, bool grey, bool fogged, const List& out) {
    const u32 h = s.combineHigh, l = s.combineLow;
    struct Cycle {
        Equation color, alpha;
    };
    std::vector<Cycle> cycles{{{colorA(bits(h, 20, 4)), colorB(bits(l, 28, 4)), colorC(bits(h, 15, 5)),
                                colorD(bits(l, 15, 3))},
                               {alphaTerm(bits(h, 12, 3)), alphaTerm(bits(l, 12, 3)),
                                alphaC(bits(h, 9, 3)), alphaTerm(bits(l, 9, 3))}}};
    if (bits(s.modeHigh, 20, 2) == 1) { // Two cycles
        cycles.push_back({{colorA(bits(h, 5, 4)), colorB(bits(l, 24, 4)), colorC(bits(h, 0, 5)),
                           colorD(bits(l, 6, 3))},
                          {alphaTerm(bits(l, 21, 3)), alphaTerm(bits(l, 3, 3)), alphaC(bits(l, 18, 3)),
                           alphaTerm(bits(l, 0, 3))}});
    }
    // With fog, the alpha of the shade is the fog. The combiner must not use it.
    const auto clean = [&](Term t, bool alpha) {
        if (t == Term::Unknown) {
            warn(out, "the combiner uses an input without an equivalent");
            return Term::Zero;
        }
        if (fogged && ((alpha && t == Term::Shade) || t == Term::ShadeAlpha)) {
            return Term::One;
        }
        return t;
    };
    std::vector<Stage> stages;
    for (Cycle& c : cycles) {
        std::vector<Operation> half[2];
        for (unsigned a = 0; a < 2; ++a) {
            Equation& e = a ? c.alpha : c.color;
            e = {clean(e.a, a), clean(e.b, a), clean(e.c, a), clean(e.d, a)};
            half[a] = operations(e);
        }
        const std::size_t count = std::max(half[0].size(), half[1].size());
        const bool passes = !stages.empty() && count == 1 && half[0][0].function == Replace &&
                            half[0][0].a == Term::Combined && half[1][0].function == Replace &&
                            half[1][0].a == Term::Combined;
        if (passes) {
            continue;
        }
        for (std::size_t i = 0; i < count; ++i) {
            Stage stage;
            for (unsigned a = 0; a < 2; ++a) {
                const Operation o = i < half[a].size()
                                        ? half[a][i]
                                        : Operation{Replace, Term::Combined, Term::Combined, Term::Combined};
                const Term terms[3]{o.a, o.b, o.c};
                const unsigned read = o.function == Replace ? 1 : o.function == Mix || o.function == MultiplyAdd ? 3 : 2;
                u8 constant = N64_ZERO;
                bool taken = false;
                for (unsigned k = 0; k < 3; ++k) {
                    const Operand q = operandOf(terms[k < read ? k : read - 1], a, grey);
                    if (k < read && q.source == kUnit1) {
                        warn(out, "a combiner needs a second sampled texture");
                    }
                    stage.source |= q.source << (16 * a + 4 * k);
                    stage.operand |= q.operand << (12 * a + 4 * k);
                    if (usesConstant(terms[k < read ? k : read - 1])) {
                        if (taken && constant != q.constant) {
                            warn(out, "one combiner stage needs two constants");
                        }
                        constant = q.constant, taken = true;
                    }
                }
                stage.function |= u32(o.function) << 16 * a;
                (a ? stage.alpha : stage.color) = constant;
            }
            stages.push_back(stage);
        }
    }
    if (fogged) { // Mix the result with the fog color. The factor is the primary alpha.
        Stage stage;
        stage.source = kConstant | kPrevious << 4 | kPrimary << 8 | (kPrevious | kPrevious << 4 | kPrevious << 8) << 16;
        stage.operand = 2u << 8;
        stage.function = Mix;
        stage.color = N64_FOG;
        stages.push_back(stage);
    }
    if (stages.size() > 6) {
        warn(out, "the combiner needs more than six stages");
        stages.resize(6);
    }
    std::vector<citrogx::n64::CombinerStage> words;
    for (const Stage& stage : stages) {
        words.push_back({stage.source, stage.operand, stage.function, 0, 0, u8(stage.color), u8(stage.alpha)});
    }
    const N64Combiner c = citrogx::n64::combiner(words.data(), unsigned(words.size()));
    const auto [at, fresh] = combinerNumbers_.try_emplace(keyOf(c), unsigned(combiners_.size()));
    if (fresh) {
        combiners_.push_back(c);
    }
    return at->second;
}

// ---- Render modes ----

u8 Converter::modeOf(const State& s) const {
    if (!s.ownMode) {
        return N64_BY_LAYER;
    }
    const u32 m = s.modeLow;
    const bool two = bits(s.modeHigh, 20, 2) == 1;
    const bool blends = m & 0x4000 && bits(m, two ? 16 : 18, 2) == 0 && bits(m, two ? 20 : 22, 2) == 1;
    const bool edge = m & 0x1000 || (m & 3) == 1;
    const bool depth = m & 0x10, writes = m & 0x20, decal = (m & 0xC00) == 0xC00;
    if (!depth && !writes) {
        return blends ? N64_CLEAR : edge ? N64_EDGE : N64_OPAQUE;
    }
    if (blends) {
        return decal ? N64_CLEAR_DECAL_Z : writes ? N64_CLEAR_WRITE_Z : N64_CLEAR_Z;
    }
    return decal ? N64_OPAQUE_DECAL_Z : edge ? N64_EDGE_Z : N64_OPAQUE_Z;
}

// ---- Images ----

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
    const u8* colors = format == CI && palette ? source_.bytes(palette, size == Bits4 ? 32 : 512) : nullptr;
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
            const unsigned four = row[x / 2] >> (x & 1 ? 0 : 4) & 15, eight = size == Bits8 ? row[x] : 0;
            const unsigned sixteen = size == Bits16 ? row[2 * x] << 8 | row[2 * x + 1] : 0;
            u32& to = out[std::size_t(y) * width + x];
            switch (format) {
            case RGBA:
                to = size == Bits32 ? rgba(row[4 * x], row[4 * x + 1], row[4 * x + 2], row[4 * x + 3])
                                    : five(sixteen);
                break;
            case CI: {
                const unsigned n = size == Bits4 ? four : eight;
                to = colors ? five(colors[2 * n] << 8 | colors[2 * n + 1]) : 0;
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
unsigned Converter::picture(const std::vector<u32>& rgba, unsigned width, unsigned height, Format format,
                            Size size, const std::string& name) {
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
                           : format == IA ? (size == Bits8 ? PixelFormat::LA4 : PixelFormat::LA8)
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
    std::string key = keyOf(t);
    key.append(p.pixels.begin(), p.pixels.end());
    const auto [at, fresh] = pictureNumbers_.try_emplace(std::move(key), unsigned(pictures_.size()));
    if (fresh) {
        pictures_.push_back(std::move(p));
    }
    return at->second;
}

unsigned Converter::image(Address pixels, Format format, Size size, unsigned width, unsigned height,
                          Address palette) {
    if (size > Bits32) throw std::invalid_argument("invalid texture size");
    const unsigned row = size == Bits4 ? (width + 1) / 2 : width << (size - 1);
    return picture(decode(pixels, palette, format, size, width, height, row), width, height, format, size,
                   source_.name(pixels));
}

bool Converter::samplerOf(const State& s, unsigned number, const Corner& corner, const List& out,
                          Sampler& to) {
    const Tile& t = s.tiles[number & 7];
    const auto found = s.memory.find(t.memory);
    if (found == s.memory.end() || !found->second.from) {
        warn(out, "a triangle uses a texture that the list did not load");
        return false;
    }
    const Load& load = found->second;
    const auto format = Format(t.format);
    const auto size = Size(t.size);
    unsigned rowBytes = t.line * 8u * (size == Bits32 ? 2 : 1);
    Address from = load.from;
    unsigned rows;
    if (load.tile) {
        const unsigned source = load.size == Bits4 ? load.width / 2 : load.width << (load.size - 1);
        from += std::size_t(load.top >> 2) * source +
                (load.size == Bits4 ? (load.left >> 2) / 2 : (load.left >> 2) << (load.size - 1));
        rowBytes = source;
        rows = (load.bottom >> 2) - (load.top >> 2) + 1;
    } else {
        if (!rowBytes) {
            warn(out, "a tile has no line size");
            return false;
        }
        rows = load.bytes / rowBytes;
    }
    const unsigned stored = load.tile ? (load.right >> 2) - (load.left >> 2) + 1
                                      : (size == Bits4 ? rowBytes * 2 : rowBytes >> (size - 1));
    const unsigned tileSize[2]{(t.right - t.left) / 4u + 1, (t.bottom - t.top) / 4u + 1};
    const unsigned have[2]{stored, rows}, mask[2]{t.maskS, t.maskT}, mode[2]{t.modeS, t.modeT},
        shift[2]{t.shiftS, t.shiftT}, start[2]{t.left, t.top};
    unsigned wanted[2];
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
        }
    }
    // The GPU has no images below eight texels. Store more than one period of a small one.
    const unsigned small[2]{wrap[0] ? wanted[0] : 0, wrap[1] ? wanted[1] : 0};
    const bool turns[2]{wrap[0] == 2, wrap[1] == 2};
    for (unsigned k = 0; k < 2; ++k) {
        if (small[k] && small[k] < 8) {
            wanted[k] = 8, wrap[k] = 1;
        }
    }
    const Address palette = s.palettes[size == Bits4 ? t.palette : 0];
    if (format == CI) {
        if (!palette) {
            warn(out, "a color-indexed tile has no matching palette");
            return false;
        }
        if (size == Bits8) {
            for (unsigned i = 1; i < 16; ++i) {
                if (s.palettes[i] != palette + i * 32) {
                    warn(out, "a CI8 tile needs a contiguous 256-color palette");
                    return false;
                }
            }
        }
    }
    const std::vector<u32> texels = decode(from, palette, format, size, std::clamp(stored, 1u, 1024u),
                                           std::clamp(rows, 1u, 1024u), rowBytes);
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
        return std::min(at, std::max(1u, std::min(have[k], 1024u)) - 1);
    };
    const unsigned across = std::max(1u, std::min(stored, 1024u));
    for (unsigned y = 0; y < wanted[1]; ++y) {
        for (unsigned x = 0; x < wanted[0]; ++x) {
            tile[std::size_t(y) * wanted[0] + x] = texels[std::size_t(place(y, 1)) * across + place(x, 0)];
        }
    }
    to.image = picture(tile, wanted[0], wanted[1], format, size, source_.name(from));
    const Image& image = pictures_[to.image].image;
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

// ---- Materials ----

unsigned Converter::materialOf(const State& s, const Corner& corner, const List& out) {
    N64Material m{};
    m.image = 0xFFFF;
    m.mode = modeOf(s);
    m.cull = u8((s.geometry & CullBack ? 1 : 0) | (s.geometry & CullFront ? 2 : 0));
    const bool lit = corner.geometry & Lighting, fogged = s.geometry & Fog;
    bool grey = false;
    if (s.textured) {
        Sampler sampler{};
        if (samplerOf(s, s.tile, corner, out, sampler)) {
            m.image = u16(sampler.image);
            m.wrapS = sampler.wrapS, m.wrapT = sampler.wrapT;
            for (unsigned k = 0; k < 2; ++k) {
                m.uv[k] = sampler.scale[k], m.uv[2 + k] = sampler.offset[k];
            }
            grey = sampler.grey;
            m.flags |= sampler.points ? N64_POINTS : 0;
            m.flags |= corner.geometry & TextureGen ? N64_REFLECT : 0;
        }
    }
    const unsigned combiner = combinerOf(s, grey, fogged, out);
    if (combiner > 255) {
        warn(out, "more than 256 combiners");
    }
    m.combiner = u8(combiner);
    const N64Combiner& c = combiners_[combiner];
    bool primitive = false, environment = false;
    for (unsigned i = 0; i < 6; ++i) {
        for (u8 k : {c.color[i], c.alpha[i]}) {
            primitive |= k == N64_PRIMITIVE || k == N64_PRIMITIVE_ALPHA;
            environment |= k == N64_ENVIRONMENT || k == N64_ENVIRONMENT_ALPHA;
        }
    }
    if (primitive && s.ownPrimitive) {
        m.flags |= N64_OWN_PRIMITIVE;
        std::copy(s.primitive, s.primitive + 4, m.primitive);
    }
    if (environment && s.ownEnvironment) {
        m.flags |= N64_OWN_ENVIRONMENT;
        std::copy(s.environment, s.environment + 4, m.environment);
    }
    if (lit) {
        m.flags |= N64_LIT;
        const unsigned n = s.lightCount;
        if (s.ownLight[0] && s.ownLight[n]) {
            m.flags |= N64_OWN_LIGHT;
            for (unsigned k = 0; k < 3; ++k) {
                m.light[k] = s.lights[0].color[k], m.ambient[k] = s.lights[n].color[k];
                m.direction[k] = s.lights[0].direction[k];
            }
        } else if (s.ownLight[0] != s.ownLight[n]) {
            warn(out, "a list sets a part of the lights");
        }
        if (n > 1) {
            warn(out, "more than one light");
        }
    }
    if (fogged) {
        m.flags |= N64_FOGGED;
        if (s.ownFog && s.ownFogRange) {
            m.flags |= N64_OWN_FOG;
            std::copy(s.fog, s.fog + 4, m.fog);
            // The GPU has z / w from -1 to 0. The N64 has it from -1 to 1.
            m.fogScale = 2.f * float(s.fogScale) / 255.f;
            m.fogStart = float(s.fogScale + s.fogStart) / 255.f;
        }
    }
    const auto [at, fresh] = materialNumbers_.try_emplace(keyOf(m), unsigned(materials_.size()));
    if (fresh) {
        materials_.push_back(m);
    }
    return at->second;
}

// ---- Commands ----

void Converter::triangle(State& s, List& out, std::map<std::array<u8, 16>, u16>& known,
                         const ListOptions& o, unsigned a, unsigned b, unsigned c) {
    if (a < 64 && b < 64 && c < 64 && !s.corners[a].set && !s.corners[b].set && !s.corners[c].set) {
        for (unsigned i : {a, b, c}) { // The program loads the vertices before it calls the list.
            out.loose.push_back(u16(i));
        }
        return;
    }
    if (a >= 64 || b >= 64 || c >= 64 || !s.corners[a].set || !s.corners[b].set || !s.corners[c].set) {
        warn(out, "a triangle uses a vertex that the list did not load");
        return;
    }
    const Corner& first = s.corners[a];
    const auto lights = [](const Corner& v) { return v.geometry & (Lighting | TextureGen); };
    if (lights(first) != lights(s.corners[b]) || lights(first) != lights(s.corners[c])) {
        warn(out, "a triangle has vertices with different light");
    }
    const unsigned material = materialOf(s, first, out);
    // Start a new part if the state changes. Find an older part if the order is free.
    const auto free = [&](unsigned number) {
        const u8 mode = materials_[number].mode;
        return mode == N64_OPAQUE_Z || mode == N64_EDGE_Z || (mode == N64_BY_LAYER && o.anyOrder);
    };
    std::size_t n = out.parts.size();
    for (std::size_t i = n; i--;) {
        if (out.parts[i].material == material) {
            n = i;
            break;
        }
        if (!free(material) || !free(out.parts[i].material)) {
            break;
        }
    }
    if (n == out.parts.size()) {
        out.parts.push_back({material, {}});
    }
    const bool lit = lights(first);
    const u8* flat = s.geometry & Smooth ? nullptr : first.source.color;
    for (unsigned i : {a, b, c}) {
        const SourceVertex& v = s.corners[i].source;
        const u8* color = flat ? flat : v.color;
        N64Vertex to{v.place[0], v.place[1], v.place[2], 0, v.coordinate[0], v.coordinate[1],
                     {color[0], color[1], color[2], u8(lit ? v.color[3] >> 1 : v.color[3])}};
        std::array<u8, 16> key;
        std::memcpy(key.data(), &to, 16);
        const auto [at, fresh] = known.try_emplace(key, u16(out.vertices.size()));
        if (fresh) {
            if (out.vertices.size() == 65535) {
                warn(out, "more than 65,535 vertices");
                return;
            }
            out.vertices.push_back(to);
        }
        out.parts[n].indices.push_back(at->second);
    }
}

void Converter::run(Address list, State& s, List& out, std::map<std::array<u8, 16>, u16>& known,
                    const ListOptions& o, unsigned depth) {
    if (!depth) {
        remaining_ = kCommandLimit;
    }
    if (depth > 18) {
        warn(out, "lists call each other too deeply");
        return;
    }
    const bool ex2 = code_ == Microcode::F3DEX2, ex = code_ != Microcode::Fast3D;
    for (unsigned i = 0;; ++i) {
        if (!remaining_) {
            warn(out, "display list did not terminate within the command limit");
            return;
        }
        --remaining_;
        const Command c = source_.command(list, i);
        const u32 h = c.high, l = u32(c.low);
        const u8 op = u8(h >> 24);
        const auto set = [&](u64& word, unsigned shift, unsigned count, u64 value) {
            const u64 mask = ((u64(1) << count) - 1) << shift;
            word = (word & ~mask) | (value & mask);
        };
        const auto otherMode = [&](unsigned shift, unsigned count, bool high) {
            if (shift >= 32 || !count || count > 32 - shift) {
                warn(out, "invalid other mode field");
                return;
            }
            u64 word = high ? s.modeHigh : s.modeLow;
            set(word, shift, count, l);
            (high ? s.modeHigh : s.modeLow) = u32(word);
            if (!high && shift + count > 3) {
                s.ownMode = true;
            }
        };
        const auto geometry = [&](u32 cleared, u32 sets) {
            // The original microcode has other places for the culling bits.
            const auto common = [&](u32 v) {
                if (!ex2) {
                    const u32 smooth = v & 0x200 ? u32(Smooth) : 0u;
                    v = (v & ~0x3202u & ~u32(Smooth)) | (v & 0x1000 ? u32(CullFront) : 0u) |
                        (v & 0x2000 ? u32(CullBack) : 0u) | smooth;
                }
                return v;
            };
            s.geometry = (s.geometry & ~common(cleared)) | common(sets);
        };
        const auto vertices = [&](unsigned first, unsigned count) {
            const Address from = source_.resolve(c.low);
            for (unsigned k = 0; k < count; ++k) {
                if (first + k >= 64) {
                    warn(out, "a list loads more than 64 vertices");
                    return;
                }
                Corner& v = s.corners[first + k];
                v.source = source_.vertex(from, k);
                v.geometry = s.geometry;
                v.scaleS = s.scaleS, v.scaleT = s.scaleT;
                v.set = true;
            }
        };
        const auto light = [&](unsigned number) {
            if (number < 8) {
                s.lights[number] = source_.light(source_.resolve(c.low));
                s.ownLight[number] = true;
            }
        };

        // Commands of the vertex processor.
        if (ex2) {
            switch (op) {
            case 0x01:
                vertices(bits(h, 1, 7) - bits(h, 12, 8), bits(h, 12, 8));
                continue;
            case 0x05:
                triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2, bits(h, 0, 8) / 2);
                continue;
            case 0x06:
            case 0x07:
                triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2, bits(h, 0, 8) / 2);
                triangle(s, out, known, o, bits(l, 16, 8) / 2, bits(l, 8, 8) / 2, bits(l, 0, 8) / 2);
                continue;
            case 0xD7:
                s.scaleS = u16(l >> 16), s.scaleT = u16(l);
                s.tile = u8(bits(h, 8, 3));
                s.textured = bits(h, 1, 7);
                continue;
            case 0xD9:
                geometry(~h & 0xFFFFFF, l);
                continue;
            case 0xDC:
                if (bits(h, 0, 8) == 10) {
                    const int n = int(bits(h, 8, 8) * 8 / 24) - 2;
                    if (n >= 0) {
                        light(unsigned(n));
                    }
                }
                continue;
            case 0xDB:
                if (bits(h, 16, 8) == 2) {
                    s.lightCount = std::clamp(l / 24, 1u, 7u);
                } else if (bits(h, 16, 8) == 8) {
                    s.fogScale = s16(l >> 16), s.fogStart = s16(l), s.ownFogRange = true;
                }
                continue;
            case 0xE2:
            case 0xE3: {
                const unsigned count = bits(h, 0, 8) + 1;
                otherMode(32 - bits(h, 8, 8) - count, count, op == 0xE3);
                continue;
            }
            case 0xDE:
                if (bits(h, 16, 8)) {
                    list = source_.resolve(c.low);
                    i = ~0u;
                } else {
                    run(source_.resolve(c.low), s, out, known, o, depth + 1);
                }
                continue;
            case 0xDF:
                return;
            case 0xDA:
            case 0xD8:
                warn(out, "a list changes the matrix");
                continue;
            default:
                break;
            }
        } else {
            switch (op) {
            case 0x04:
                if (ex) {
                    vertices(bits(h, 16, 8) / 2, bits(h, 10, 6));
                } else {
                    vertices(bits(h, 16, 4), bits(h, 20, 4) + 1);
                }
                continue;
            case 0xBF: {
                const unsigned by = ex ? 2 : 10;
                triangle(s, out, known, o, bits(l, 16, 8) / by, bits(l, 8, 8) / by, bits(l, 0, 8) / by);
                continue;
            }
            case 0xB1:
            case 0xB5:
                if (ex) {
                    triangle(s, out, known, o, bits(h, 16, 8) / 2, bits(h, 8, 8) / 2, bits(h, 0, 8) / 2);
                    triangle(s, out, known, o, bits(l, 16, 8) / 2, bits(l, 8, 8) / 2, bits(l, 0, 8) / 2);
                    continue;
                }
                break;
            case 0xBB:
                s.scaleS = u16(l >> 16), s.scaleT = u16(l);
                s.tile = u8(bits(h, 8, 3));
                s.textured = bits(h, 0, 8);
                continue;
            case 0xB7:
                geometry(0, l);
                continue;
            case 0xB6:
                geometry(l, 0);
                continue;
            case 0x03:
                if (const unsigned n = bits(h, 16, 8); n >= 0x86 && n <= 0x94) {
                    light((n - 0x86) / 2);
                }
                continue;
            case 0xBC:
                if (bits(h, 0, 8) == 2) {
                    s.lightCount = std::clamp((l - 0x80000000u) / 32 - 1, 1u, 7u);
                } else if (bits(h, 0, 8) == 8) {
                    s.fogScale = s16(l >> 16), s.fogStart = s16(l), s.ownFogRange = true;
                }
                continue;
            case 0xB9:
            case 0xBA:
                otherMode(bits(h, 8, 8), bits(h, 0, 8), op == 0xBA);
                continue;
            case 0x06:
                if (bits(h, 16, 8)) {
                    list = source_.resolve(c.low);
                    i = ~0u;
                } else {
                    run(source_.resolve(c.low), s, out, known, o, depth + 1);
                }
                continue;
            case 0xB8:
                return;
            case 0x01:
            case 0xBD:
                warn(out, "a list changes the matrix");
                continue;
            default:
                break;
            }
        }

        // Commands of the pixel processor. All microcodes have the same ones.
        switch (op) {
        case 0x00:
        case 0xC0:
        case 0xE0: // No operation
        case 0xE6: // Wait for the pipe, the tile, the load or the picture.
        case 0xE7:
        case 0xE8:
        case 0xE9:
        case 0xFE: // Depth buffer
            break;
        case 0xFD:
            s.source = {};
            s.source.from = source_.resolve(c.low);
            s.source.size = u8(bits(h, 19, 2));
            s.source.width = u16(bits(h, 0, 12) + 1);
            break;
        case 0xF5: {
            Tile& t = s.tiles[bits(l, 24, 3)];
            t.format = u8(bits(h, 21, 3)), t.size = u8(bits(h, 19, 2));
            t.line = u16(bits(h, 9, 9)), t.memory = u16(bits(h, 0, 9));
            t.palette = u8(bits(l, 20, 4));
            t.modeT = u8(bits(l, 18, 2)), t.maskT = u8(bits(l, 14, 4)), t.shiftT = u8(bits(l, 10, 4));
            t.modeS = u8(bits(l, 8, 2)), t.maskS = u8(bits(l, 4, 4)), t.shiftS = u8(bits(l, 0, 4));
            break;
        }
        case 0xF2: {
            Tile& t = s.tiles[bits(l, 24, 3)];
            t.left = u16(bits(h, 12, 12)), t.top = u16(bits(h, 0, 12));
            t.right = u16(bits(l, 12, 12)), t.bottom = u16(bits(l, 0, 12));
            break;
        }
        case 0xF3: { // Load a block of texels.
            Load load = s.source;
            const unsigned texels = bits(l, 12, 12) + 1;
            load.bytes = load.size == Bits4 ? (texels + 1) / 2 : texels << (load.size - 1);
            s.memory[s.tiles[bits(l, 24, 3)].memory] = load;
            break;
        }
        case 0xF4: { // Load a rectangle of a larger image.
            Load load = s.source;
            load.tile = true;
            load.left = u16(bits(h, 12, 12)), load.top = u16(bits(h, 0, 12));
            load.right = u16(bits(l, 12, 12)), load.bottom = u16(bits(l, 0, 12));
            s.memory[s.tiles[bits(l, 24, 3)].memory] = load;
            break;
        }
        case 0xF0: {
            // Each palette color occupies one word in the high half of TMEM.
            const unsigned base = s.tiles[bits(l, 24, 3)].memory;
            const unsigned count = bits(l, 14, 10) + 1;
            if (base < 256 || base % 16 || count % 16 || base + count > 512 || !s.source.from) {
                warn(out, "palette upload does not cover complete 16-color banks");
                break;
            }
            for (unsigned i = 0; i < count / 16; ++i) {
                s.palettes[(base - 256) / 16 + i] = s.source.from + i * 32;
            }
            break;
        }
        case 0xFC:
            s.combineHigh = h & 0xFFFFFF, s.combineLow = l;
            break;
        case 0xFB:
        case 0xFA:
        case 0xF8: {
            const u8 color[4]{u8(l >> 24), u8(l >> 16), u8(l >> 8), u8(l)};
            u8* to = op == 0xFB ? s.environment : op == 0xFA ? s.primitive : s.fog;
            std::copy(color, color + 4, to);
            (op == 0xFB ? s.ownEnvironment : op == 0xFA ? s.ownPrimitive : s.ownFog) = true;
            break;
        }
        default: {
            std::ostringstream text;
            text << "command 0x" << std::hex << unsigned(op) << " has no equivalent";
            warn(out, text.str());
            break;
        }
        }
    }
}

Converter::State Converter::start(const ListOptions& options) {
    State s;
    s.geometry = options.geometry;
    s.combineHigh = 0xFFFFFF, s.combineLow = 0xFFFE793C; // The shade.
    s.modeHigh = 2u << 12;                               // Linear filter, one cycle.
    if (options.before) {
        List other{};
        other.from = options.before;
        std::map<std::array<u8, 16>, u16> known;
        run(options.before, s, other, known, {.geometry = options.geometry}, 0);
        s.ownPrimitive = s.ownEnvironment = false; // The program keeps these colors in its state.
    }
    return s;
}

unsigned Converter::material(Address from, const ListOptions& options) {
    List out{};
    out.from = from;
    State s = start(options);
    std::map<std::array<u8, 16>, u16> known;
    run(from, s, out, known, options, 0);
    Corner corner;
    corner.geometry = s.geometry;
    corner.scaleS = s.scaleS, corner.scaleT = s.scaleT;
    return materialOf(s, corner, out);
}

unsigned Converter::list(Address from, const ListOptions& options) {
    const auto key = std::make_tuple(from, options.anyOrder, options.geometry, options.before);
    const auto [at, fresh] = listNumbers_.try_emplace(key, unsigned(lists_.size()));
    if (!fresh) {
        return at->second;
    }
    List out{};
    out.from = from;
    State s = start(options);
    std::map<std::array<u8, 16>, u16> known;
    run(from, s, out, known, options, 0);
    if (s.ownPrimitive) {
        out.flags |= N64_SETS_PRIMITIVE;
        std::copy(s.primitive, s.primitive + 4, out.primitive);
    }
    if (s.ownEnvironment) {
        out.flags |= N64_SETS_ENVIRONMENT;
        std::copy(s.environment, s.environment + 4, out.environment);
    }
    if (!out.loose.empty()) {
        out.flags |= N64_LOOSE;
        out.parts.insert(out.parts.begin(), {kLoose, std::move(out.loose)});
    }
    if (!out.vertices.empty()) {
        for (unsigned k = 0; k < 3; ++k) {
            float low = 1e9f, high = -1e9f;
            for (const N64Vertex& v : out.vertices) {
                const float x = k == 0 ? v.x : k == 1 ? v.y : v.z;
                low = std::min(low, x), high = std::max(high, x);
            }
            out.center[k] = (low + high) / 2, out.extent[k] = (high - low) / 2;
        }
    }
    lists_.push_back(std::move(out));
    return at->second;
}

// ---- Output ----

bool Converter::write(const std::string& packPath, const std::string& tablesPath,
                      const std::vector<Name>& names, const std::vector<Texture>& textures,
                      const std::vector<Name>& looks) const {
    N64Pack pack{};
    static_assert(sizeof pack == 128);
    pack.magic = N64_PACK_MAGIC, pack.version = N64_PACK_VERSION;
    std::vector<u8> data(sizeof pack);
    const auto align = [&](std::size_t to) { data.resize((data.size() + to - 1) / to * to); };
    pack.imageStart = u32(data.size()), pack.imageCount = u32(pictures_.size());
    data.resize(data.size() + pictures_.size() * sizeof(Image));
    align(128);
    pack.vertexStart = u32(data.size());
    std::vector<u32> firstVertex, firstIndex;
    for (const List& l : lists_) {
        firstVertex.push_back(pack.vertexCount);
        const auto* p = reinterpret_cast<const u8*>(l.vertices.data());
        data.insert(data.end(), p, p + l.vertices.size() * sizeof(N64Vertex));
        pack.vertexCount += u32(l.vertices.size());
    }
    align(128);
    pack.indexStart = u32(data.size());
    for (const List& l : lists_) {
        for (const Part& part : l.parts) {
            firstIndex.push_back(pack.indexCount);
            const auto* p = reinterpret_cast<const u8*>(part.indices.data());
            data.insert(data.end(), p, p + part.indices.size() * 2);
            pack.indexCount += u32(part.indices.size());
        }
    }
    for (std::size_t i = 0; i < pictures_.size(); ++i) {
        align(128);
        const std::size_t place = pack.imageStart + i * sizeof(Image);
        Image image = pictures_[i].image;
        image.data = std::int32_t(data.size() - place);
        std::memcpy(data.data() + place, &image, sizeof image);
        data.insert(data.end(), pictures_[i].pixels.begin(), pictures_[i].pixels.end());
    }
    align(128);
    pack.size = u32(data.size());
    u32 key = 2166136261u;
    for (std::size_t i = sizeof pack; i < data.size(); ++i) {
        key = (key ^ data[i]) * 16777619u;
    }
    pack.key = key;
    std::memcpy(data.data(), &pack, sizeof pack);
    std::ofstream file(packPath, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));

    std::ofstream t(tablesPath);
    t << "/* Made by tools/n64 of CitroGX. */\n#include \"citrogx/n64.h\"\n\n";
    const auto bytes = [&](const u8* p, unsigned count) {
        t << '{';
        for (unsigned i = 0; i < count; ++i) {
            t << (i ? "," : "") << unsigned(p[i]);
        }
        t << '}';
    };
    char number[64];
    const auto real = [&](float v) {
        std::snprintf(number, sizeof number, "%.9g", double(v));
        std::string text = number;
        if (text.find_first_of(".en") == std::string::npos) {
            text += ".0";
        }
        return text + "f";
    };
    t << "static const N64Combiner combiners[] = {\n";
    for (const N64Combiner& c : combiners_) {
        t << "{{";
        for (unsigned i = 0; i < c.count; ++i) {
            t << (i ? "," : "") << "0x" << std::hex << c.words[i] << std::dec << 'u';
        }
        t << "}," << unsigned(c.count) << ',' << unsigned(c.stages) << ',';
        bytes(c.color, 6), t << ',', bytes(c.alpha, 6);
        t << ",{0,0}},\n";
    }
    t << "};\nconst N64Tables n64Tables = {" << key << "u, combiners, " << combiners_.size() << ", 0, 0};\n\n";
    const auto material = [&](const N64Material& m) {
        t << "{.image=" << m.image << ",.combiner=" << unsigned(m.combiner) << ",.mode=" << unsigned(m.mode)
          << ",.flags=" << unsigned(m.flags) << ",.cull=" << unsigned(m.cull) << ",.wrapS=" << unsigned(m.wrapS)
          << ",.wrapT=" << unsigned(m.wrapT) << ",.uv={" << real(m.uv[0]) << ',' << real(m.uv[1]) << ','
          << real(m.uv[2]) << ',' << real(m.uv[3]) << "},.primitive=";
        bytes(m.primitive, 4), t << ",.environment=";
        bytes(m.environment, 4), t << ",.fog=";
        bytes(m.fog, 4), t << ",.ambient=";
        bytes(m.ambient, 4), t << ",.light=";
        bytes(m.light, 4), t << ",.direction={";
        t << int(m.direction[0]) << ',' << int(m.direction[1]) << ',' << int(m.direction[2])
          << "},.fogScale=" << real(m.fogScale) << ",.fogStart=" << real(m.fogStart) << '}';
    };
    t << "static const N64Material materials[] = {\n";
    for (const N64Material& m : materials_) {
        material(m), t << ",\n";
    }
    t << "};\nstatic const N64Part parts[] = {\n";
    std::vector<std::size_t> firstPart;
    std::size_t part = 0;
    for (const List& l : lists_) {
        firstPart.push_back(part);
        for (const Part& p : l.parts) {
            t << '{';
            p.material == kLoose ? t << "0," : t << "materials+" << p.material << ',';
            t << firstIndex[part] << ',' << p.indices.size() << "},\n";
            ++part;
        }
    }
    t << "{0,0,0}};\n\n";
    for (const Name& n : names) {
        const List& l = lists_[n.number];
        t << "const N64List " << n.name << "[1] = {{parts+" << firstPart[n.number] << ',' << l.parts.size()
          << ',' << l.flags << ',' << firstVertex[n.number] << ",{" << real(l.center[0]) << ','
          << real(l.center[1]) << ',' << real(l.center[2]) << "},{" << real(l.extent[0]) << ','
          << real(l.extent[1]) << ',' << real(l.extent[2]) << "},";
        bytes(l.primitive, 4), t << ',', bytes(l.environment, 4);
        t << "}};\n";
    }
    for (const Name& n : looks) {
        t << "const N64Material " << n.name << " = ";
        material(materials_[n.number]), t << ";\n";
    }
    for (const Texture& n : textures) {
        t << "const N64Texture " << n.name << "[1] = {{" << n.number << ',' << n.left << ',' << n.top << ',' << n.width << ',' << n.height
          << ",0}};\n";
    }
    file.close();
    t.close();
    return bool(file) && bool(t);
}

void Converter::report(std::FILE* to) const {
    std::size_t vertices = 0, indices = 0, parts = 0, pixels = 0;
    for (const List& l : lists_) {
        vertices += l.vertices.size(), parts += l.parts.size();
        for (const Part& p : l.parts) {
            indices += p.indices.size();
        }
    }
    for (const Picture& p : pictures_) {
        pixels += p.pixels.size();
    }
    std::fprintf(to, "%zu lists, %zu parts, %zu vertices, %zu triangles, %zu materials, %zu combiners\n",
                 lists_.size(), parts, vertices, indices / 3, materials_.size(), combiners_.size());
    std::fprintf(to, "%zu images with %zu KiB\n", pictures_.size(), pixels / 1024);
    for (const auto& [text, count] : warnings_) {
        std::fprintf(to, "warning: %s (%u)\n", text.c_str(), count);
    }
}

} // namespace fast3d
