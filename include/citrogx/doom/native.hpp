// C++17 binding for an ahead-of-time GZDoom build. This header has no renderer,
// game, VM or allocator dependency. The generated table owns the function pointers.
#ifndef CITROGX_DOOM_NATIVE_HPP
#define CITROGX_DOOM_NATIVE_HPP

#include <cstddef>
#include <cstdint>

namespace citrogx::doom {

template <typename Context> struct Body {
    unsigned size;
    unsigned ops;      // Start of this shape's instruction numbers.
    unsigned controls; // Start of the branch and result-width fields.
    int (*run)(Context&);
};

struct ControlOps {
    std::uint8_t jump, call, constantCall;
};

// Bind once after the port has constructed its target-specific constants.
// Only a complete structural match may execute. The callbacks still use the
// target's own register slots, object layout and typed operands. read(i) must
// return the numeric instruction word with its operation in the low byte.
// Tables must be sorted by size. The signed 16-bit slot also reserves -1.
template <typename Context, std::size_t N, std::size_t M, std::size_t K, class Read>
constexpr int findBody(const Body<Context> (&table)[N], const unsigned char (&ops)[M],
                       const unsigned (&controls)[K], ControlOps kinds, unsigned size, Read read) {
    static_assert(N <= 32767, "too many native bodies");
    if (!size || size > M) {
        return -1;
    }
    std::size_t lo = 0, hi = N;
    while (lo < hi) {
        const auto mid = (lo + hi) / 2;
        if (table[mid].size < size) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (; lo < N && table[lo].size == size; ++lo) {
        const auto& body = table[lo];
        std::size_t at = body.controls;
        if (!body.run || body.ops > M - size || at > K) {
            continue;
        }
        unsigned i = 0;
        for (; i < size; ++i) {
            const std::uint32_t word = read(i);
            const auto op = std::uint8_t(word);
            if (op != ops[body.ops + i]) {
                break;
            }
            if (op == kinds.jump) {
                if (at == K || (word >> 8) != controls[at++]) {
                    break;
                }
            } else if (op == kinds.call || op == kinds.constantCall) {
                if (at == K || (word >> 24) != (controls[at++] >> 16)) {
                    break;
                }
            }
        }
        if (i == size) {
            return static_cast<int>(lo);
        }
    }
    return -1;
}

// Older engine call sites may pass a positive result capacity but no
// destination for a void or discarded result. Never write through null.
constexpr int resultCapacity(const void* destination, int capacity) {
    return destination || capacity < 0 ? capacity : 0;
}

// A simple return can bypass the normal frame setup when its result is an
// argument in one register bank. Vector components must be consecutive in
// both the register bank and the caller's argument list.
constexpr int argumentSlot(const std::uint8_t* types, unsigned count, std::uint8_t bank,
                           unsigned reg, unsigned width) {
    if (!types || !width || width > count || width > 3) {
        return -1;
    }
    for (unsigned i = 0; i <= count - width; ++i) {
        if (types[i] != bank) {
            continue;
        }
        if (reg) {
            --reg;
            continue;
        }
        for (unsigned j = 1; j < width; ++j) {
            if (types[i + j] != bank) {
                return -1;
            }
        }
        return static_cast<int>(i);
    }
    return -1;
}

} // namespace citrogx::doom
#endif
