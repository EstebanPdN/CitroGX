#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string_view>

namespace citrogx::lua50 {

// T{} represents nil. Keep the values small and give them nonthrowing copies.
// Each callback sees only its own arguments and any values it pushes.
template <class T, int Capacity> class HostStack {
    static_assert(Capacity > 0 && Capacity < 10000);
    std::array<T, Capacity> slots_{};
    int base_{}, top_{};

public:
    using Callback = int (*)(HostStack&, void*);
    struct Binding {
        std::string_view name;
        Callback invoke;
        void* context{};
    };
    static constexpr int allResults = -1;

    int top() const { return top_ - base_; }
    T* at(int index) {
        if (index > 0 && index <= top()) {
            return &slots_[base_ + index - 1];
        }
        if (index < 0 && index >= -top()) {
            return &slots_[top_ + index];
        }
        return nullptr;
    }
    bool setTop(int index) {
        if (index < -top() - 1 || index > Capacity - base_) {
            return false;
        }
        const int end = index < 0 ? top_ + index + 1 : base_ + index;
        while (top_ > end) {
            slots_[--top_] = T{};
        }
        while (top_ < end) {
            slots_[top_++] = T{};
        }
        return true;
    }
    bool push(const T& value) {
        if (top_ == Capacity) {
            return false;
        }
        slots_[top_++] = value;
        return true;
    }
    bool pushValue(int index) {
        auto* value = at(index);
        return value && push(*value);
    }
    bool remove(int index) {
        auto* dst = at(index);
        if (!dst) {
            return false;
        }
        for (; dst < &slots_[top_ - 1]; ++dst) {
            *dst = *(dst + 1);
        }
        return setTop(-2);
    }
    bool insert(int index) {
        auto* dst = at(index);
        if (!dst) {
            return false;
        }
        const T last = slots_[top_ - 1];
        for (auto* p = &slots_[top_ - 1]; p > dst; --p) {
            *p = *(p - 1);
        }
        *dst = last;
        return true;
    }

    // Resolve exact names. Pass a pre-normalized name for other conventions.
    static const Binding* find(std::span<const Binding> table, std::string_view name) {
        for (const auto& entry : table) {
            if (entry.name == name) {
                return &entry;
            }
        }
        return nullptr;
    }

    // Invalid requests leave the stack unchanged. Once invoked, the callback
    // consumes its arguments even on failure. The prefix always survives.
    bool call(const Binding& binding, int arguments, int wanted) {
        if (!binding.invoke || arguments < 0 || arguments > top() || wanted < allResults ||
            wanted > Capacity - (top_ - arguments)) {
            return false;
        }
        const int parent = base_;
        base_ = top_ - arguments;
        const int produced = binding.invoke(*this, binding.context);
        const bool ok = produced >= 0 && produced <= top();
        const int count = !ok ? 0 : wanted == allResults ? produced : wanted;
        for (int i = 0; i < count; ++i) {
            if (i < produced) {
                const int src = top_ - produced + i;
                if (base_ + i != src) {
                    slots_[base_ + i] = slots_[src];
                }
            } else {
                slots_[base_ + i] = T{};
            }
        }
        while (top_ > base_ + count) {
            slots_[--top_] = T{};
        }
        top_ = base_ + count;
        base_ = parent;
        return ok;
    }
};

// A private reference table for non-nil host values. Never mix these IDs
// with another table. As in Lua, a released integer can be reused.
template <class T, int Capacity> class HostRefs {
    static_assert(Capacity > 0 && Capacity <= 0x7ffffffc);
    struct Slot {
        T value{};
        int next{-1};
    };
    std::array<Slot, Capacity> slots_{};
    int used_{}, free_{-1};

public:
    static constexpr int noRef = -2;
    int retain(const T& value) {
        if (free_ < 0 && used_ == Capacity) {
            return noRef;
        }
        const int i = free_ < 0 ? used_++ : free_;
        auto& slot = slots_[i];
        free_ = slot.next;
        slot.next = noRef; // occupied
        slot.value = value;
        return i + 3; // reserve entries 1 and 2
    }
    T* get(int id) {
        if (id < 3 || id - 3 >= used_ || slots_[id - 3].next != noRef) {
            return nullptr;
        }
        return &slots_[id - 3].value;
    }
    bool release(int id) {
        auto* value = get(id);
        if (!value) {
            return false;
        }
        *value = T{};
        slots_[id - 3].next = free_;
        free_ = id - 3;
        return true;
    }
};

} // namespace citrogx::lua50
