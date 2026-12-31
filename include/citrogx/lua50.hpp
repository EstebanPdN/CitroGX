#pragma once

#include <cstdint>
#include <span>

namespace citrogx::lua50 {

// The generator uses the same signed convention for RK operands and captures.
// A negative index refers to the constant pool or to a parent upvalue.
constexpr unsigned index(int source) {
    return source < 0 ? static_cast<unsigned>(-(source + 1)) : static_cast<unsigned>(source);
}

template<class Frame>
struct Entry {
    std::uint32_t key, offset;
    std::uint8_t nups, params, vararg, stack;
    std::uint16_t constants, children;
    int count;
    int (*run)(Frame&, int);
};

struct Shape {
    unsigned nups, params, vararg, stack, constants, children;
    std::span<const unsigned> words;
};

// Use the full word sequence and the metadata, including equal-key entries.
template<class Frame>
constexpr const Entry<Frame>* find(std::span<const Entry<Frame>> bank,
                                  std::span<const unsigned> patterns, Shape input) {
    std::uint32_t key = 0;
    for (auto word : input.words) key = key * 33u + word;
    std::size_t lo = 0, hi = bank.size();
    while (lo < hi) {
        const auto mid = lo + (hi - lo) / 2;
        if (bank[mid].key < key) lo = mid + 1;
        else hi = mid;
    }
    for (; lo < bank.size() && bank[lo].key == key; ++lo) {
        const auto& e = bank[lo];
        if (e.nups != input.nups || e.params != input.params || e.vararg != input.vararg ||
            e.stack != input.stack || e.constants != input.constants || e.children != input.children ||
            e.count < 1 || static_cast<std::size_t>(e.count) != input.words.size() ||
            e.offset > patterns.size() || input.words.size() > patterns.size() - e.offset) continue;
        const auto pattern = patterns.subspan(e.offset, input.words.size());
        std::size_t i = 0;
        while (i < pattern.size() && pattern[i] == input.words[i]) ++i;
        if (i == pattern.size()) return &e;
    }
    return nullptr;
}

// One shared cell per captured register. The adapter owns the cells. Relocate
// open references after stack growth and close them before reusing the slots.
template<class T>
class Cell {
    T closed_{};
    T* slot_{};

public:
    Cell() = default;
    Cell(const Cell&) = delete;
    Cell& operator=(const Cell&) = delete;
    bool open() const { return slot_ != nullptr; }
    void bind(T& slot) { slot_ = &slot; }
    T& value() { return slot_ ? *slot_ : closed_; }
    void close() {
        if (slot_) {
            closed_ = *slot_;
            slot_ = nullptr;
        }
    }
};

} // namespace citrogx::lua50
