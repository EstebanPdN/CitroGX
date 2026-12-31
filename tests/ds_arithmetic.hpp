#pragma once

#include <citrogx/ds/arithmetic.h>
#include <citrogx/ds/transfer.hpp>

#include <cstdint>

inline bool checkDsArithmetic() {
    // Include full-width boundaries and fixed-point normalization inputs.
    const std::int64_t values[] = {
        INT64_MIN,
        INT64_MIN + 1,
        -(INT64_C(1) << 61),
        -(INT64_C(1) << 56),
        INT32_MIN,
        -4097,
        -3,
        -1,
        0,
        1,
        2,
        3,
        7,
        8,
        11,
        4095,
        4096,
        INT32_MAX,
        (INT64_C(1) << 53) - 1,
        (INT64_C(1) << 56),
        (INT64_C(1) << 61) - 1,
        INT64_MAX,
    };
    for (auto n : values) {
        for (auto d : values) {
            const auto result = cgxDsDivide(n, d);
            const bool overflow = n == INT64_MIN && d == -1;
            const auto q = !d ? (n < 0 ? 1 : -1) : overflow ? INT64_MIN : n / d;
            const auto r = !d ? n : overflow ? 0 : n % d;
            if (result.quotient != q || result.remainder != r) {
                return false;
            }
            std::int64_t fastQ = 11, fastR = 13;
            if (cgxDsTryDivide(n, d, &fastQ, &fastR)) {
                if (!d || fastQ != q || fastR != r) {
                    return false;
                }
            } else if (fastQ != 11 || fastR != 13) {
                return false;
            }
        }
    }

    // Force a large dividend that rounds to the next multiple in binary64.
    std::int64_t q = 0, r = 0;
    if (!cgxDsTryDivide((INT64_C(1) << 56) - 1, -32, &q, &r) || q != 1 - (INT64_C(1) << 51) ||
        r != 31) {
        return false;
    }
    const std::uint64_t roots[] = {1, 2, 4096, 65535, 65536, 3037000500u, UINT32_MAX};
    for (auto root : roots) {
        const auto square = root * root;
        if (cgxDsSqrt(square - 1) != root - 1 || cgxDsSqrt(square) != root ||
            cgxDsSqrt(square + 1) != root) {
            return false;
        }
    }
    const std::int32_t v[] = {-3, 4, 12};
    if (cgxDsSqrt(UINT64_MAX) != UINT32_MAX || cgxDsLengthSquared3(v) != 169 ||
        cgxDsRoundedLength(169) != 13 || cgxDsDivideQ12(-1, 3) != -1365 ||
        cgxDsDivideQ12(INT32_MIN, -1) != 0 || cgxDsRoundQ32ToQ12(-524288) != 0 ||
        cgxDsRoundQ32ToQ12(524288) != 1 || cgxDsFixed12(cgxDsProduct(-13, 4096)) != -13 ||
        cgxDsWord(0x80000000u) != INT32_MIN) {
        return false;
    }

    // One tile is enough to exercise every Morton lane without a framebuffer.
    std::uint32_t tile[64]{}, doubled[64]{};
    for (unsigned y = 0; y < 8; ++y) {
        std::uint32_t source[8];
        for (unsigned x = 0; x < 8; ++x) {
            source[x] = 0xab123400u + 8 * y + x;
        }
        citrogx::ds::tileRow<1>(source, tile, y);
        if (y < 4) {
            citrogx::ds::tileRow<2>(source, doubled, y);
        }
    }
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 8; ++x) {
            unsigned index = 0;
            for (unsigned bit = 0; bit < 3; ++bit) {
                index |= ((x >> bit) & 1u) << (bit * 2);
                index |= (((7 - y) >> bit) & 1u) << (bit * 2 + 1);
            }
            if (citrogx::ds::tiledOffset(16, 16, 8 + x, y) != 192 + index ||
                tile[index] != 0x123400abu + (8 * y + x) * 256 ||
                doubled[index] != 0x123400abu + (8 * (y / 2) + x / 2) * 256) {
                return false;
            }
        }
    }
    return true;
}
