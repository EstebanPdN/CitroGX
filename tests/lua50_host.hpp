#pragma once
#include <citrogx/lua50_host.hpp>
#include <climits>

namespace citrogx::test {
inline bool lua50HostContract() {
    using Stack = lua50::HostStack<int, 5>;
    Stack s;
    if (s.at(0) || s.at(INT_MIN) || s.at(-10000) || s.at(-10001) || s.setTop(INT_MAX)) {
        return false;
    }
    if (!s.push(13) || !s.push(21) || !s.pushValue(1) || !s.insert(-2)) {
        return false;
    }
    if (*s.at(1) != 13 || *s.at(-1) != 21 || !s.remove(2) || s.top() != 2) {
        return false;
    }
    if (s.setTop(-4) || !s.setTop(-1) || !s.setTop(5) || s.push(99) || *s.at(5) != 0) {
        return false;
    }
    if (!s.setTop(2) || s.pushValue(3) || s.remove(0) || s.insert(-3)) {
        return false;
    }

    int stride = 2;
    const Stack::Binding entries[]{
        {"scale",
         [](Stack& frame, void* ctx) {
             if (frame.top() != 1 || frame.at(-2) || frame.setTop(-3)) {
                 return -1;
             }
             return frame.push(*frame.at(1) * *static_cast<int*>(ctx)) ? 1 : -1;
         },
         &stride},
        {"bad", [](Stack& frame, void*) { return frame.top() + 1; }},
    };
    auto* scale = Stack::find(entries, "scale");
    if (Stack::find(entries, "Scale") || !scale || s.call(*scale, 3, 1) || s.call(*scale, 1, 5)) {
        return false;
    }
    if (!s.call(*scale, 1, 2) || s.top() != 3 || *s.at(1) != 13 || *s.at(2) != 42 || *s.at(3) != 0) {
        return false;
    }
    if (s.call(entries[1], 2, Stack::allResults) || s.top() != 1 || *s.at(1) != 13) {
        return false;
    }

    Stack::Binding target = *scale;
    const Stack::Binding nested{"nested",
                                [](Stack& frame, void* arg) {
                                    auto* binding = static_cast<const Stack::Binding*>(arg);
                                    return frame.call(*binding, 1, Stack::allResults) ? 1 : -1;
                                },
                                &target};
    if (!s.call(nested, 1, 1) || *s.at(1) != 26 || !s.call(*scale, 1, 0) || s.top()) {
        return false;
    }

    lua50::HostRefs<int, 2> refs;
    const int a = refs.retain(12), b = refs.retain(18);
    if (a != 3 || b != 4 || refs.retain(7) != refs.noRef || refs.get(INT_MIN)) {
        return false;
    }
    if (!refs.release(a) || refs.release(a) || refs.get(a) || refs.retain(9) != a) {
        return false;
    }
    return *refs.get(a) == 9 && *refs.get(b) == 18;
}
} // namespace citrogx::test
