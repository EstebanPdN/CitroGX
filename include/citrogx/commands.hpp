// PICA200 commands start with a value and a header. The header specifies
// the register, byte mask, extra value count and register increment mode.
// Pad each command to an even number of words.
#ifndef CITROGX_COMMANDS_HPP
#define CITROGX_COMMANDS_HPP

#include "packets.hpp"

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace citrogx {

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
#if defined(__3DS__) && defined(__arm__) && !defined(__thumb__) && !defined(CITROGX_SCALAR)
            if (n > 1 && !(reinterpret_cast<std::uintptr_t>(in) & 3)) {
                // GPU order is already correct. Keep the first split row above.
                const auto* src = in + 16;
                auto* dst = at_ + 5;
                unsigned left = n - 1;
                __asm__ volatile("1: ldmia %[src]!, {r0-r3}\n"
                                 "stmia %[dst]!, {r0-r3}\n"
                                 "subs %[left], %[left], #1\n"
                                 "bne 1b"
                                 : [src] "+&r"(src), [dst] "+&r"(dst), [left] "+&r"(left)
                                 :
                                 : "r0", "r1", "r2", "r3", "cc", "memory");
            } else
#endif
            {
                for (unsigned i = 1; i < n; ++i) {
                    std::memcpy(at_ + 4 * i + 1, in + 16 * i, 16);
                }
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
        const auto& packet = packets::kIndexed[strip];
        u32* draw = at_;
        copy(packet.data(), packet.size());
        draw[4] = 0x80000000u | byteOffset;
        draw[6] = count;
        return true;
    }
    // Draw triangles (0), a strip (0x100) or a fan (0x200). The first
    // vertex is relative to the active vertex buffer, in vertices.
    bool arrays(unsigned primitive, u32 count, u32 first = 0) {
        if ((primitive != 0 && primitive != 0x100 && primitive != 0x200) || count < 3 || !room(22)) {
            return false;
        }
        const auto& packet = packets::kArrays[primitive >> 8];
        u32* draw = at_;
        copy(packet.data(), packet.size());
        draw[6] = count;
        draw[8] = first;
        return true;
    }
    // End a render list after the last draw. A caller that borrows only
    // the tail of a larger list passes the number of words before data().
    // An odd prefix cannot end at a packet boundary. Validate the entire
    // suffix before writing the flush, invalidation and finalization.
    bool finishDraws(std::size_t prefixWords = 0) {
        const auto alignment = (prefixWords + size()) & 3;
        if ((alignment & 1) || !room(8 + alignment)) {
            return false;
        }
        one(reg::PictureFlush, 1);
        one(reg::PictureInvalidate, 1);
        one(reg::EarlyDepthClear, 1);
        one(reg::Finalize, 0x12345678);
        if (alignment) {
            one(reg::Finalize, 0x12345678);
        }
        return true;
    }

    // Reserve up to four words to align the list length to 16 bytes. If this writer starts in the
    // middle of a list, pass the number of words before it. That number must be even.
    void finish(std::size_t prefixWords = 0) {
        one(reg::Finalize, 0x12345678);
        if ((prefixWords + size()) & 3) {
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
