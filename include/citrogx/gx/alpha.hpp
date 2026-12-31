// SPDX-License-Identifier: MIT
// Exact single-test selection over the discrete 8-bit alpha domain.
#pragma once
#include <citrogx/native_format.h>

namespace citrogx::gx {
namespace detail {
struct AlphaBank {
    // Alpha occupies one of five regions: < lo, == lo, between, == hi, > hi.
    // Each mask records which regions pass a GX comparison, in GX enum order.
    static constexpr unsigned low[8]{0, 1, 2, 3, 28, 29, 30, 31};
    static constexpr unsigned high[8]{0, 7, 8, 15, 16, 23, 24, 31};
    struct Selection {
        std::uint8_t word, ref;
    };
    std::uint8_t masks[2][4][8][8]{};
    Selection select[32][32]{};
    consteval AlphaBank() {
        for (unsigned same = 0; same < 2; ++same) {
            for (unsigned a = 0; a < 8; ++a) {
                for (unsigned b = 0; b < 8; ++b) {
                    unsigned x = low[a], y = same ? low[b] : high[b];
                    masks[same][0][a][b] = x & y;
                    masks[same][1][a][b] = x | y;
                    masks[same][2][a][b] = x ^ y;
                    masks[same][3][a][b] = 31 ^ (x ^ y);
                }
            }
        }
        using C = native::Compare;
        constexpr C tests[]{C::Never,   C::Less,     C::Equal,        C::LessEqual,
                            C::Greater, C::NotEqual, C::GreaterEqual, C::Always};
        for (unsigned valid = 0; valid < 32; ++valid) {
            // A distinct upper endpoint exists only when bit 3 is present.
            for (unsigned ref = 1; ref <= 1 + unsigned(bool(valid & 8)); ++ref) {
                for (unsigned op = 1; op < 7; ++op) {
                    const auto pass = valid & (ref == 1 ? low[op] : high[op]);
                    select[valid][pass] = {std::uint8_t(native::alphaWord(tests[op], 0)),
                                           std::uint8_t(ref)};
                }
            }
            select[valid][0] = {std::uint8_t(native::alphaWord(C::Never, 0)), 0};
            select[valid][valid] = {std::uint8_t(native::alphaWord(C::Always, 0)), 0};
        }
    }
};
inline constexpr AlphaBank exactBank{};
} // namespace detail

// Returns false without modifying word when one PICA comparison is insufficient.
// All four joins are commutative, so either input can supply the lower endpoint.
[[nodiscard]] constexpr bool exactAlpha(std::uint32_t& word, unsigned a, unsigned x, unsigned join,
                                        unsigned b, unsigned y) {
    if (a > 7 || b > 7 || x > 255 || y > 255 || join > 3) {
        return false;
    }
    const bool reverse = x > y;
    const unsigned lo = reverse ? y : x, hi = reverse ? x : y;
    const unsigned valid =
        (lo > 0 ? 1 : 0) | 2 | (hi - lo > 1 ? 4 : 0) | (hi != lo ? 8 : 0) | (hi < 255 ? 16 : 0);
    const auto& bank = detail::exactBank;
    const unsigned pass = bank.masks[hi == lo][join][reverse ? b : a][reverse ? a : b] & valid;
    const auto test = bank.select[valid][pass];
    if (test.word) {
        const unsigned refs[]{0, lo, hi};
        word = test.word | (refs[test.ref] << 8);
        return true;
    }
    // A one-value interior gap can also be named directly.
    if (hi - lo == 2 && (pass == 4 || (valid ^ pass) == 4)) {
        word =
            native::alphaWord(pass == 4 ? native::Compare::Equal : native::Compare::NotEqual, lo + 1);
        return true;
    }
    return false;
}
} // namespace citrogx::gx
