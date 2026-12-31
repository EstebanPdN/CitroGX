// PICA200 commands start with a value and a header. The header specifies
// the register, byte mask, extra value count and register increment mode.
// Pad each command to an even number of words.
#ifndef CITROGX_COMMANDS_HPP
#define CITROGX_COMMANDS_HPP

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace citrogx {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s16 = std::int16_t;

namespace reg { // Names as in 3dbrew's "GPU/Internal Registers"
enum : unsigned {
    Finalize = 0x010,
    FaceCulling = 0x040,
    ViewportWidth = 0x041,
    ClipPlane = 0x047,
    DepthMapScale = 0x04D,
    EarlyDepthFunction = 0x061,
    EarlyDepthTest1 = 0x062,
    EarlyDepthClear = 0x063,
    ScissorMode = 0x065,
    ViewportPlace = 0x068,
    EarlyDepthData = 0x06A,
    DepthMapEnable = 0x06D,
    RenderSize = 0x06E,
    UnitConfig = 0x080,
    Unit0Shadow = 0x08B,
    LightingEnable0 = 0x08F,
    CombinerBuffer = 0x0E0,
    FogColor = 0x0E1,
    CombinerBufferColor = 0x0FD,
    ColorOperation = 0x100,
    BlendFunction = 0x101,
    LogicOperation = 0x102,
    BlendColor = 0x103,
    AlphaTest = 0x104,
    StencilTest = 0x105,
    StencilOperation = 0x106,
    DepthColorMask = 0x107,
    PictureInvalidate = 0x110,
    PictureFlush = 0x111,
    ColorRead = 0x112,
    DepthFormat = 0x116,
    ColorFormat = 0x117,
    EarlyDepthTest2 = 0x118,
    PictureBlock32 = 0x11B,
    DepthPlace = 0x11C,
    GasDepthFunction = 0x126,
    FragmentShadow = 0x130,
    LightingEnable1 = 0x1C6,
    VertexBase = 0x200,
    VertexFormatLow = 0x201,
    VertexBuffer0 = 0x203,
    IndexBuffer = 0x227,
    VertexCount = 0x228,
    GeometryConfig = 0x229,
    FirstVertex = 0x22A,
    DrawArrays = 0x22E,
    DrawElements = 0x22F,
    VertexFunction = 0x231,
    FixedIndex = 0x232,
    FixedData = 0x233,
    AttributeCount = 0x242,
    StartDraw = 0x245,
    GeometryConfig2 = 0x253,
    PrimitiveConfig = 0x25E,
    PrimitiveRestart = 0x25F,
    Bools = 0x2B0,
    VertexInput = 0x2B9,
    VertexEntry = 0x2BA,
    VertexPermutation = 0x2BB,
    FloatIndex = 0x2C0,
    FloatData = 0x2C1,
};
// Each texture unit: border color, size, parameters, levels, address.
constexpr unsigned kUnitBorder[3]{0x081, 0x091, 0x099};
constexpr unsigned kUnitType[3]{0x08E, 0x096, 0x09E};
// Each stage: sources, operands, operation, constant, scale.
constexpr unsigned kStage[6]{0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0, 0x0F8};
} // namespace reg

constexpr u32 commandHead(unsigned reg, unsigned mask, unsigned further, bool nextRegisters) {
    return (nextRegisters ? 0x80000000u : 0u) | further << 20 | mask << 16 | reg;
}
inline u32 bitsOf(float f) {
    u32 b;
    std::memcpy(&b, &f, 4);
    return b;
}
// PICA floats use a sign bit, seven exponent bits and 16 or 23 fraction bits.
inline u32 float24(float f) {
    const u32 i = bitsOf(f);
    const int exponent = int(i >> 23 & 255) - 127 + 63;
    if (exponent < 0) {
        return i >> 31 << 23;
    }
    if (exponent > 127) {
        return i >> 31 << 23 | 0x7F0000;
    }
    return i >> 31 << 23 | u32(exponent) << 16 | (i & 0x7FFFFF) >> 7;
}
inline u32 float31(float f) {
    const u32 i = bitsOf(f);
    const int exponent = int(i >> 23 & 255) - 127 + 63;
    if (exponent < 0) {
        return i >> 31 << 30;
    }
    if (exponent > 127) {
        return i >> 31 << 30 | 0x3F800000;
    }
    return i >> 31 << 30 | u32(exponent) << 23 | (i & 0x7FFFFF);
}

// Borrow the half-open range [begin, end) of one command buffer. Keep input
// arrays separate from that range. The writer never flushes or submits it.
// Check room() before using the unchecked methods one, run, copy, rows,
// matrices and finish. The bool methods check the whole packet first and
// leave the buffer and position unchanged on failure.
class Words {
public:
    Words() = default;
    Words(u32* begin, u32* end) : begin_(begin), at_(begin), end_(end) {}
    // Check the word budget for the entire draw before the first write.
    bool room(std::size_t words) const {
        return at_ && at_ <= end_ && words <= std::size_t(end_ - at_);
    }
    std::size_t size() const { return begin_ ? std::size_t(at_ - begin_) : 0; }
    u32* data() const { return begin_; }
    u32* at() const { return at_; }

    void one(unsigned r, u32 value, unsigned mask = 15) {
        at_[0] = value;
        at_[1] = commandHead(r, mask, 0, false);
        at_ += 2;
    }
    // Write 1 to 256 consecutive registers. Reserve count + 1 words rounded up to even.
    void run(unsigned r, const u32* v, unsigned count) {
        if (!count) {
            return;
        }
        burst(r, 15, true, v, count);
    }
    void copy(const u32* v, std::size_t count) {
        if (!count) {
            return;
        }
        std::memcpy(at_, v, count * sizeof(u32));
        at_ += count;
    }
    // Write 1 to 256 values with one four-bit byte mask. If consecutive is
    // true, advance one register per value. A null input writes zeroes.
    bool write(unsigned r, unsigned mask, bool consecutive, const u32* values, unsigned count) {
        if (r >= 0x300 || mask > 15 || !count || count > 256 || (consecutive && count > 0x300 - r) ||
            !room((count + 2) & ~1u)) {
            return false;
        }
        burst(r, mask, consecutive, values, count);
        return true;
    }
    // Write to the same register, e.g. a lookup table port.
    bool repeat(unsigned r, const u32* values, unsigned count) {
        return write(r, 15, false, values, count);
    }
    // Each input row already holds four 32-bit floats in GPU order (w,z,y,x).
    // Use offset 0 for the vertex shader or -0x30 for the geometry shader.
    // Each command holds at most 256 values. Reserve 4*count words plus four
    // per group of up to 64 rows. Check both groups before writing either.
    bool packedRows(unsigned first, unsigned count, const void* wzyx, int offset = 0) {
        if (!wzyx || !count || first >= 96 || count > 96 - first || (offset != 0 && offset != -0x30) ||
            !room(4 * count + (count > 64 ? 8 : 4))) {
            return false;
        }
        const auto* in = static_cast<const unsigned char*>(wzyx);
        while (count) {
            const unsigned n = count > 64 ? 64 : count;
            one(reg::FloatIndex + offset, 0x80000000u | first);
            std::memcpy(at_, in, 4);
            at_[1] = commandHead(reg::FloatData + offset, 15, 4 * n - 1, false);
            // Keep the copies fixed in size for short runs on ARM11.
            std::memcpy(at_ + 2, in + 4, 12);
            for (unsigned i = 1; i < n; ++i) {
                std::memcpy(at_ + 4 * i + 1, in + 16 * i, 16);
            }
            at_[4 * n + 1] = 0;
            at_ += 4 * n + 2;
            in += n * 16;
            first += n;
            count -= n;
        }
        return true;
    }
    // Write up to 64 uniform rows in w, z, y, x order.
    void rows(unsigned first, unsigned count, const float (*v)[4]) {
        if (!count) {
            return;
        }
        u32* o = at_;
        o[0] = 0x80000000u | first;
        o[1] = commandHead(reg::FloatIndex, 15, 0, false);
        o[2] = bitsOf(v[0][3]);
        o[3] = commandHead(reg::FloatData, 15, 4 * count - 1, false);
        o[4] = bitsOf(v[0][2]), o[5] = bitsOf(v[0][1]), o[6] = bitsOf(v[0][0]);
        o += 7;
        for (unsigned i = 1; i < count; ++i, o += 4) {
            o[0] = bitsOf(v[i][3]), o[1] = bitsOf(v[i][2]), o[2] = bitsOf(v[i][1]),
            o[3] = bitsOf(v[i][0]);
        }
        *o++ = 0;
        at_ = o;
    }
    // Pack up to 20 three-row matrices into one upload.
    void matrices(unsigned first, unsigned count, const float (*const* m)[4]) {
        if (!count) {
            return;
        }
        u32* o = at_;
        o[0] = 0x80000000u | first;
        o[1] = commandHead(reg::FloatIndex, 15, 0, false);
        o[3] = commandHead(reg::FloatData, 15, 12 * count - 1, false);
        o[2] = bitsOf(m[0][0][3]);
        o[4] = bitsOf(m[0][0][2]), o[5] = bitsOf(m[0][0][1]), o[6] = bitsOf(m[0][0][0]);
        o += 7;
        for (unsigned n = 0; n < count; ++n) {
            for (unsigned i = n ? 0 : 1; i < 3; ++i, o += 4) {
                const float* v = m[n][i];
                o[0] = bitsOf(v[3]), o[1] = bitsOf(v[2]), o[2] = bitsOf(v[1]), o[3] = bitsOf(v[0]);
            }
        }
        *o++ = 0;
        at_ = o;
    }
    // Draw triangles or a strip with 16-bit indices. The offset is in
    // bytes from VertexBase. Bit 31 selects 16-bit indices and may be set.
    bool indexed(u32 byteOffset, u32 count, bool strip = false) {
        if ((byteOffset & 1) || count < 3 || !room(30)) {
            return false;
        }
        constexpr auto h = [](unsigned r, unsigned mask = 15) { return u32(mask << 16 | r); };
        const u32 words[]{
            strip ? 0x100u : 0x300u,
            h(reg::PrimitiveConfig, 2),
            1,
            h(reg::PrimitiveRestart),
            0x80000000u | byteOffset,
            h(reg::IndexBuffer),
            count,
            h(reg::VertexCount),
            0,
            h(reg::FirstVertex),
            strip ? 0u : 0x100u,
            h(reg::GeometryConfig, 2),
            strip ? 0u : 0x100u,
            h(reg::GeometryConfig2, 2),
            0,
            h(reg::StartDraw, 1),
            1,
            h(reg::DrawElements),
            1,
            h(reg::StartDraw, 1),
            0,
            h(reg::GeometryConfig, 2),
            0,
            h(reg::GeometryConfig2, 2),
            1,
            h(reg::VertexFunction),
            0,
            h(reg::PrimitiveConfig, 8),
            0,
            h(reg::PrimitiveConfig, 8),
        };
        copy(words, sizeof words / sizeof *words);
        return true;
    }
    // Draw triangles (0), a strip (0x100) or a fan (0x200). The first
    // vertex is relative to the active vertex buffer, in vertices.
    bool arrays(unsigned primitive, u32 count, u32 first = 0) {
        if ((primitive != 0 && primitive != 0x100 && primitive != 0x200) || count < 3 || !room(22)) {
            return false;
        }
        constexpr auto h = [](unsigned r, unsigned mask = 15) { return u32(mask << 16 | r); };
        const u32 words[]{
            primitive,   h(reg::PrimitiveConfig, 2), 1,     h(reg::PrimitiveRestart),
            0x80000000u, h(reg::IndexBuffer),        count, h(reg::VertexCount),
            first,       h(reg::FirstVertex),        1,     h(reg::GeometryConfig2, 1),
            0,           h(reg::StartDraw, 1),       1,     h(reg::DrawArrays),
            1,           h(reg::StartDraw, 1),       0,     h(reg::GeometryConfig2, 1),
            1,           h(reg::VertexFunction),
        };
        copy(words, sizeof words / sizeof *words);
        return true;
    }
    // Reserve up to four words to align the list length to 16 bytes.
    void finish() {
        one(reg::Finalize, 0x12345678);
        if (size() & 3) {
            one(reg::Finalize, 0x12345678);
        }
    }

private:
    void burst(unsigned r, unsigned mask, bool next, const u32* v, unsigned count) {
        at_[0] = v ? v[0] : 0;
        at_[1] = commandHead(r, mask, count - 1, next);
        if (v) {
            for (unsigned i = 1; i < count; ++i) {
                at_[1 + i] = v[i];
            }
        } else if (count > 1) {
            std::memset(at_ + 2, 0, (count - 1) * sizeof(u32));
        }
        at_ += count + 1;
        if (!(count & 1)) {
            *at_++ = 0;
        }
    }
    u32 *begin_{}, *at_{}, *end_{};
};

} // namespace citrogx

#endif
