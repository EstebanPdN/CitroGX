#pragma once
#include <citrogx/gx/alpha.hpp>

namespace citrogx::test {
inline bool gxAlphaContract() {
    auto source = [](unsigned cmp, unsigned x, unsigned ref) {
        const bool values[]{false, x<ref, x == ref, x <= ref, x> ref, x != ref, x >= ref, true};
        return values[cmp];
    };
    auto target = [](unsigned word, unsigned x) {
        const unsigned ref = word >> 8;
        const bool values[]{false, true, x == ref, x != ref, x<ref, x <= ref, x> ref, x >= ref};
        return !(word & 1) || values[(word >> 4) & 7];
    };
    std::uint32_t word = 0xf00d;
    if (gx::exactAlpha(word, 8, 0, 0, 7, 255) || gx::exactAlpha(word, 0, 1, 4, 7, 2) ||
        gx::exactAlpha(word, 0, 256, 0, 1, 4) || word != 0xf00d) {
        return false;
    }
    constexpr unsigned refs[]{0, 1, 2, 3, 127, 129, 252, 253, 254, 255};
    for (unsigned x : refs) {
        for (unsigned y : refs) {
            for (unsigned a = 0; a < 8; ++a) {
                for (unsigned b = 0; b < 8; ++b) {
                    for (unsigned op = 0; op < 4; ++op) {
                        word = 0xf00d;
                        bool exact = gx::exactAlpha(word, a, x, op, b, y);
                        if (!exact && word != 0xf00d) {
                            return false;
                        }
                        unsigned count = 0, changes = 0;
                        bool last = false;
                        for (unsigned i = 0; i < 256; ++i) {
                            bool l = source(a, i, x), r = source(b, i, y);
                            bool pass = op == 0 ? l && r : op == 1 ? l || r : op == 2 ? l != r : l == r;
                            if (exact && target(word, i) != pass) {
                                return false;
                            }
                            count += pass;
                            changes += i != 0 && pass != last;
                            last = pass;
                        }
                        // One threshold, a single accepted value or a single rejected value.
                        if (exact != (changes <= 1 || count == 1 || count == 255)) {
                            return false;
                        }
                    }
                }
            }
        }
    }
    return true;
}
} // namespace citrogx::test
