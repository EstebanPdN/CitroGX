// Contracts between pretranslated code, its bus and the renderer.
// There is no CPU object or instruction reader here.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace citrogx::snes {

// Bind immutable script successors during compilation. Each record in
// source order references a function supplied by the port. A cursor names
// the source offset of a record. It is never a command number.
template <class State> struct Entry {
    using Function = void (*)(State&);
    std::uint32_t cursor;
    Function run;
};

template <class State, std::size_t N> class LinkedSites {
    std::array<Entry<State>, N> sites;

public:
    // Input must be sorted, unique and complete. Form a different table for
    // each image and register-width mode that changes instruction boundaries.
    consteval explicit LinkedSites(std::array<Entry<State>, N> resolved) : sites(resolved) {
        for (std::size_t i = 0; i < N; ++i) {
            if (!sites[i].run || (i && sites[i - 1].cursor >= sites[i].cursor)) {
                std::abort(); // A constant-expression error at the binding site.
            }
        }
    }
    // A miss leaves state unchanged. Stop the caller and report the cursor.
    bool enter(std::uint32_t cursor, State& state) const {
        std::size_t lo = 0, hi = N;
        while (lo < hi) {
            const auto mid = lo + (hi - lo) / 2;
            if (sites[mid].cursor < cursor) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo == N || sites[lo].cursor != cursor) {
            return false;
        }
        sites[lo].run(state);
        return true;
    }
};

struct BinaryResult {
    std::uint16_t value;
    bool negative, zero, carry, overflow;
};

// Binary ADC and SBC. Carry means no borrow for subtraction. The caller
// preserves the high accumulator byte in 8-bit mode. No decimal adjustment.
template <unsigned Bits, bool Subtract = false>
constexpr BinaryResult binary(std::uint16_t a, std::uint16_t b, bool carry) {
    static_assert(Bits == 8 || Bits == 16);
    constexpr unsigned sign = 1u << (Bits - 1), mask = 2 * sign - 1;
    const unsigned x = a & mask, y = (b & mask) ^ (Subtract ? mask : 0);
    const unsigned sum = x + y + unsigned(carry), result = sum & mask;
    return {std::uint16_t(result), bool(result & sign), !result, sum > mask,
            bool(~(x ^ y) & (x ^ result) & sign)};
}

// Convert source clock intervals to another cadence without drift. Keep
// one instance per timeline. Advance at the same boundary as a state save.
template <std::uint32_t From, std::uint32_t To> class Clock {
    static_assert(From && To);
    std::uint32_t remainder_{};

public:
    constexpr std::uint64_t advance(std::uint32_t ticks) {
        const auto scaled = std::uint64_t(ticks) * To + remainder_;
        remainder_ = scaled % From;
        return scaled / From;
    }
    constexpr std::uint32_t remainder() const { return remainder_; }
    constexpr bool restore(std::uint32_t value) {
        if (value >= From) {
            return false;
        }
        remainder_ = value;
        return true;
    }
};

// Four output latches from a translated audio driver. Keep ordinary input
// writes in the game's ordered queue. Resolve the outstanding worker before
// an output read, an upload or a snapshot. Call from a single owner.
struct AudioPorts {
    using Values = std::array<std::uint8_t, 4>;
    Values published{};
    bool pending{};
    template <class Finish> bool synchronize(Finish&& finish) {
        if (!pending) {
            return true;
        }
        Values next{};
        if (!finish(next)) {
            return false;
        }
        published = next;
        pending = false;
        return true;
    }
};
} // namespace citrogx::snes
