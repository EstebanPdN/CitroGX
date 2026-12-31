// Native word arithmetic for 65C816 / Super FX graphics paths. C++20 signed
// shifts round down. Narrowing a word keeps the low 16 bits, including the sign.
#pragma once

#include <array>
#include <cstdint>
#include <span>

namespace citrogx::snes {

struct WordPoint {
    std::int16_t x, y, z;
    constexpr bool operator==(const WordPoint&) const = default;
};
using MatrixQ15 = std::array<std::int16_t, 9>; // Three rows. Points multiply from the left.
enum class Q15Overflow { Wrap, Saturate };

constexpr std::int16_t wrap16(std::int32_t n) {
    return static_cast<std::int16_t>(n);
}
constexpr std::int16_t add16(std::int16_t a, std::int16_t b) {
    return wrap16(std::int32_t(a) + b);
}
constexpr std::int16_t subtract16(std::int16_t a, std::int16_t b) {
    return wrap16(std::int32_t(a) - b);
}
constexpr std::int32_t asr32(std::int32_t n, unsigned count) {
    return n >> (count < 32 ? count : 31);
}
// DIV2 differs from ASR for -1. Wrap a sum before applying this correction.
constexpr std::int16_t div2(std::int16_t n) {
    return n == -1 ? 0 : wrap16(n >> 1);
}
constexpr std::int16_t mulQ15(std::int16_t a, std::int16_t b) {
    return wrap16((std::int32_t(a) * b) >> 15);
}

// The high byte selects one of 256 entries in a caller-supplied periodic table.
// The low byte gives the fractional distance to the next sample.
constexpr std::int16_t sampleQ15(std::span<const std::int16_t, 256> table, std::uint16_t phase) {
    const unsigned i = phase >> 8;
    const std::int32_t base = table[i], delta = table[(i + 1) & 255] - base;
    return wrap16(base + ((delta * (phase & 255)) >> 8));
}

namespace math_detail {
constexpr std::int16_t dot(WordPoint v, const MatrixQ15& m, unsigned column, Q15Overflow overflow) {
    // Shift each product before addition. Preserve +32768 for a saturating sum.
    const std::int32_t sum = ((std::int32_t(v.x) * m[column]) >> 15) +
                             ((std::int32_t(v.y) * m[column + 3]) >> 15) +
                             ((std::int32_t(v.z) * m[column + 6]) >> 15);
    if (overflow == Q15Overflow::Saturate) {
        if (sum < -32768) {
            return -32768;
        }
        if (sum > 32767) {
            return 32767;
        }
    }
    return wrap16(sum);
}
constexpr std::uint32_t magnitude(std::int16_t n) {
    return std::uint32_t(n < 0 ? -std::int32_t(n) : n);
}
} // namespace math_detail

constexpr WordPoint transformQ15(WordPoint v, const MatrixQ15& m,
                                 Q15Overflow mode = Q15Overflow::Wrap) {
    return {math_detail::dot(v, m, 0, mode), math_detail::dot(v, m, 1, mode),
            math_detail::dot(v, m, 2, mode)};
}

// Use Wrap for the simulation and Saturate when composing interpolated poses.
constexpr MatrixQ15 composeQ15(const MatrixQ15& a, const MatrixQ15& b,
                               Q15Overflow mode = Q15Overflow::Wrap) {
    MatrixQ15 out{};
    for (unsigned i = 0; i < 9; i += 3) {
        const auto row = transformQ15({a[i], a[i + 1], a[i + 2]}, b, mode);
        out[i] = row.x;
        out[i + 1] = row.y;
        out[i + 2] = row.z;
    }
    return out;
}

// Compose Z, X, Y in that order. Input phases are in turns / 65536.
// Keep the order of the Q15 truncations, including the cross terms.
constexpr MatrixQ15 rotationZXY(std::span<const std::int16_t, 256> sine, std::uint16_t x,
                                std::uint16_t y, std::uint16_t z) {
    const auto cos = [&](std::uint16_t phase) { return sampleQ15(sine, std::uint16_t(phase + 16384)); };
    const auto sx = sampleQ15(sine, x), sy = sampleQ15(sine, y), sz = sampleQ15(sine, z);
    const auto cx = cos(x), cy = cos(y), cz = cos(z);
    const auto north = mulQ15(cz, cy), east = mulQ15(sz, sy);
    const auto west = mulQ15(cz, sy), south = mulQ15(sz, cy);
    return {add16(north, mulQ15(sx, east)),
            subtract16(mulQ15(sx, west), south),
            mulQ15(cx, sy),
            mulQ15(cx, sz),
            mulQ15(cx, cz),
            subtract16(0, sx),
            subtract16(mulQ15(sx, south), west),
            add16(east, mulQ15(sx, north)),
            mulQ15(cx, cy)};
}

// Angle clockwise from +Y. Table i holds atan(i / 256) in turns / 65536.
// Equal magnitudes use exactly 1/8 turn. A zero vector follows the +X case.
constexpr std::uint16_t heading(std::span<const std::uint16_t, 256> octant, std::int16_t x,
                                std::int16_t y) {
    const auto a = math_detail::magnitude(x), b = math_detail::magnitude(y);
    unsigned angle;
    if (!b) {
        angle = 16384;
    } else if (a == b) {
        angle = 8192;
    } else if (a < b) {
        angle = octant[(a << 8) / b];
    } else {
        angle = 16384 - octant[(b << 8) / a];
    }
    if (y < 0) {
        angle = 32768 - angle;
    }
    if (x < 0) {
        angle = 0u - angle;
    }
    return std::uint16_t(angle);
}

// The particle stream carries one bit between word updates. Keep both
// values when saving the generator. The application supplies its own seed.
struct DustSequence {
    std::uint16_t state;
    bool carry{};
    constexpr std::uint16_t next() {
        const unsigned rotated = (unsigned(carry) << 15) | ((state & 255u) << 7) | (state >> 9);
        const unsigned sum = state + rotated;
        const unsigned folded = std::uint16_t(sum) + state + (sum >> 16);
        carry = folded >= 65536u;
        return state = std::uint16_t(folded + 1);
    }
};

// Clip a line against z >= 0. For opposite signs the depth interval shrinks
// on each bisection. DIV2(-1) closes the final one-unit interval at zero.
constexpr bool clipNear(WordPoint& a, WordPoint& b) {
    if (a.z >= 0 && b.z >= 0) {
        return true;
    }
    if (a.z < 0 && b.z < 0) {
        return false;
    }
    WordPoint& clipped = a.z < 0 ? a : b;
    WordPoint front = a.z < 0 ? b : a;
    do {
        const WordPoint p{div2(add16(front.x, clipped.x)), div2(add16(front.y, clipped.y)),
                          div2(add16(front.z, clipped.z))};
        if (p.z > 0) {
            front = p;
        } else {
            clipped = p;
        }
    } while (clipped.z < 0);
    return true;
}

// Perspective with focal length 256. Limit the dominant axis and scale the
// other axis in proportion. Keep signed z for visibility and face tests.
constexpr WordPoint projectWord(WordPoint p, std::int16_t centerX, std::int16_t centerY) {
    const auto x = math_detail::magnitude(p.x), y = math_detail::magnitude(p.y);
    const auto peak = x > y ? x : y;
    const auto depth = p.z == 0 ? 1U : math_detail::magnitude(p.z);
    const bool limited = peak >= 64U * depth;
    const std::uint32_t divisor = limited ? peak : depth;
    const std::uint32_t scale = limited ? 16383U : 256U;
    // One unsigned division per point. Multiply-high and a remainder check
    // give exact floor division on both axes, including for divisor 1.
    const std::uint32_t inv = UINT32_MAX / divisor;
    const auto axis = [&](std::int16_t input, std::uint32_t size, std::int16_t center) {
        const std::uint32_t n = size * scale;
        auto q = std::uint32_t((std::uint64_t(n) * inv) >> 32);
        q += n - q * divisor >= divisor;
        return wrap16(center + ((input < 0) != (p.z < 0) ? -std::int32_t(q) : std::int32_t(q)));
    };
    return {axis(p.x, x, centerX), axis(p.y, y, centerY), p.z};
}

// The differences wrap before the cross product. Each point behind the
// near plane reverses the winding sign used by the source visibility test.
constexpr bool facesViewer(WordPoint a, WordPoint b, WordPoint c) {
    const auto cross = std::uint32_t(std::int32_t(subtract16(b.x, a.x)) * subtract16(c.y, a.y)) -
                       std::uint32_t(std::int32_t(subtract16(c.x, a.x)) * subtract16(b.y, a.y));
    return bool((cross >> 31) ^ (a.z < 0) ^ (b.z < 0) ^ (c.z < 0));
}

// Clip projected edges against [0,width) x [0,height). Endpoints may land
// on the exclusive boundary. Rasterize with the same half-open convention.
// The depth words are preserved. A rejected line leaves both inputs intact.
constexpr bool clipScreen(WordPoint& a, WordPoint& b, std::int16_t width, std::int16_t height) {
    if (width <= 0 || height <= 0) {
        return false;
    }
    auto start = a, end = b;
    const auto plane = [&](std::int16_t WordPoint::* axis, std::int16_t WordPoint::* other,
                           std::int16_t edge, bool upper) {
        const bool outsideA = (start.*axis >= edge) == upper;
        const bool outsideB = (end.*axis >= edge) == upper;
        if (outsideA == outsideB) {
            return !outsideA;
        }
        WordPoint& out = outsideA ? start : end;
        const WordPoint& in = outsideA ? end : start;
        const auto distance = subtract16(edge, in.*axis);
        const auto rise = subtract16(out.*other, in.*other);
        const auto run = subtract16(out.*axis, in.*axis);
        out.*other = wrap16(in.*other + std::int32_t(distance) * rise / run);
        out.*axis = edge;
        return true;
    };
    constexpr auto x = &WordPoint::x, y = &WordPoint::y;
    if (!plane(x, y, 0, false) || !plane(x, y, width, true) || !plane(y, x, 0, false) ||
        !plane(y, x, height, true)) {
        return false;
    }
    a = start;
    b = end;
    return true;
}

// Integer-depth stereo, with a zero-disparity plane at 256 source units.
// Round ties away from zero. Apply to the center before projection.
constexpr std::int16_t inwardShift(std::int16_t eye, std::int16_t depth) {
    if (depth <= 256) {
        return 0;
    }
    const auto distance = math_detail::magnitude(eye) * std::uint32_t(depth - 256);
    const auto amount = std::int32_t((distance + unsigned(depth) / 2) / unsigned(depth));
    return wrap16(eye < 0 ? -amount : amount);
}

// A 1.15 reciprocal gives a signed 8.8 edge step. A single row uses 0x7fff.
constexpr std::int16_t edgeStep8_8(std::int16_t dx, std::int32_t rows) {
    if (rows <= 0) {
        return 0;
    }
    return wrap16((std::int32_t(dx) * (rows == 1 ? 32767 : 32768 / rows)) >> 7);
}

// Only the wrapped interval [-8,0) denotes positions just left of the screen.
// The other negative words represent columns in the upper half of an 8.8 line.
constexpr std::int16_t advanceEdge8_8(std::int16_t x, std::int16_t step) {
    const auto next = add16(x, step);
    return next >= -2048 && next < 0 ? 0 : next;
}

} // namespace citrogx::snes
