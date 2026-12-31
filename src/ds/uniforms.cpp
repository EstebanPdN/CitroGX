#include <citrogx/ds/uniforms.hpp>

namespace citrogx::ds {
namespace {
unsigned trailing(u32 word) {
#if defined(__GNUC__) || defined(__clang__)
    return __builtin_ctz(word);
#else
    unsigned n = 0;
    while (!(word & 1)) {
        ++n;
        word >>= 1;
    }
    return n;
#endif
}
} // namespace

std::size_t Uniforms::required() const noexcept {
    std::size_t needed = bitsDirty_ ? 2 : 0;
    for (unsigned mask = intMask_; mask; mask &= mask - 1) {
        needed += 2;
    }
    unsigned run = 0;
    for (unsigned i = 0; i < 96; ++i) {
        if (dirty_[i / 32] & (1u << (i % 32))) {
            if (run % 64 == 0) {
                needed += 4;
            }
            ++run;
            needed += 4;
        } else {
            run = 0;
        }
    }
    return needed;
}

bool Uniforms::emit(Words& out) noexcept {
    // Fast path for a complete bank. 96 float rows, at most 48 runs,
    // four integer vectors and a boolean word fit in 586 words. Long runs
    // split at 64 and cannot coexist with 48 separate runs.
    if (!out.room(586) && !out.room(required())) {
        return false;
    }
    for (unsigned page = 0; page < 3; ++page) {
        while (dirty_[page]) {
            const unsigned first = page * 32 + trailing(dirty_[page]);
            unsigned end = first;
            while (end < 96) {
                auto& word = dirty_[end / 32];
                const unsigned shift = end % 32;
                const u32 holes = ~(word >> shift);
                const unsigned n = holes ? trailing(holes) : 32;
                if (!n) {
                    break;
                }
                word &= ~((~0u >> (32 - n)) << shift);
                end += n;
                if (n + shift < 32) {
                    break;
                }
            }
            if (!out.packedRows(first, end - first, rows_ + first)) {
                return false;
            }
        }
    }
    while (intMask_) {
        const unsigned i = trailing(intMask_);
        out.one(0x2b1 + i, integers_[i]);
        intMask_ &= intMask_ - 1;
    }
    if (bitsDirty_) {
        out.one(reg::Bools, 0x7fff0000u | bits_);
        bitsDirty_ = false;
    }
    return true;
}
} // namespace citrogx::ds
