#pragma once
#include <citrogx/lua50.hpp>

// Integer adapter for tests/lua50_flow.lua only. Each prototype gets its own
// constant pool and local slots. Captures refer to shared cells across calls.
namespace citrogx::test::lua50_flow {

enum { AO_BAD_PC = -1, returned = 1, nil = -100, falseValue, trueValue, textValue,
       receiverValue, readKey, readMethod, tableValue, iteratorValue };
using Cell = lua50::Cell<int>;
struct AoFrame {
    int r[9]{}, k[4]{}, action{}, result{}, top{9};
    int list[5]{}, iterations{}, registrations{};
    char text[3]{};
    Cell slot;
    Cell* up[2]{};
    Cell* captured[2]{};
    bool good{true};

    int rk(int n) const { return n < 0 ? k[lua50::index(n)] : r[n]; }
};
using AoEntry = lua50::Entry<AoFrame>;

inline void aoStep(AoFrame&, int) {}
inline void aoMOVE(AoFrame& f, int, int a, int b) { f.r[a] = f.r[b]; }
inline void aoLOADK(AoFrame& f, int, int a, int k) { f.r[a] = f.k[k]; }
inline void aoLOADNIL(AoFrame& f, int, int a, int b) { while (a <= b) f.r[a++] = nil; }
inline void aoADD(AoFrame& f, int, int a, int b, int c) { f.r[a] = f.rk(b) + f.rk(c); }

inline void aoCLOSURE(AoFrame& f, int, int a, int child) { f.r[a] = child; }
inline void aoCLOSURE(AoFrame& f, int next, int a, int child, const int* bindings, int count) {
    for (int i = 0; i < count; ++i) {
        const int source = bindings[i];
        if (source < 0) f.captured[i] = f.up[lua50::index(source)];
        else {
            f.good &= source == 0;
            f.slot.bind(f.r[source]);
            f.captured[i] = &f.slot;
        }
    }
    aoCLOSURE(f, next, a, child);
}
inline void aoCLOSE(AoFrame& f, int, int a) { if (!a) f.slot.close(); }
inline void aoSETGLOBAL(AoFrame& f, int, int a, int key) {
    f.good &= key == f.registrations + 1 && f.r[a] == f.registrations;
    ++f.registrations;
}
inline void aoSETUPVAL(AoFrame& f, int, int a, int b) { f.up[b]->value() = f.r[a]; }
inline void aoGETUPVAL(AoFrame& f, int, int a, int b) { f.r[a] = f.up[b]->value(); }
inline void aoTFORPREP(AoFrame& f, int, int a) {
    if (f.r[a] == tableValue) {
        f.r[a+1] = f.r[a];
        f.r[a] = iteratorValue;
    }
}
inline bool aoTFORLOOP(AoFrame& f, int, int a, int results) {
    f.good &= results == 2 && f.r[a] == iteratorValue && f.r[a+1] == tableValue;
    f.good &= f.r[a+2] == (f.iterations ? f.iterations : nil);
    ++f.iterations;
    f.r[a+2] = f.iterations <= 3 ? f.iterations : nil;
    f.r[a+3] = f.iterations * 2;
    return f.r[a+2] != nil;
}
inline void aoNEWTABLE(AoFrame& f, int, int a, int, int) { f.r[a] = tableValue; }
inline void aoCONCAT(AoFrame& f, int, int a, int b, int c) {
    // The fixture uses two decimal digits.
    f.good &= c == b+1;
    f.text[0] = static_cast<char>('0' + f.r[b]);
    f.text[1] = static_cast<char>('0' + f.r[c]);
    f.r[a] = textValue;
}
inline void aoPOW(AoFrame& f, int, int a, int b, int c) {
    f.good &= f.rk(c) == 2;
    f.r[a] = f.rk(b) * f.rk(b);
}
inline void aoUNM(AoFrame& f, int, int a, int b) { f.r[a] = -f.r[b]; }
inline void aoNOT(AoFrame& f, int, int a, int b) {
    f.r[a] = f.r[b] == nil || f.r[b] == falseValue ? trueValue : falseValue;
}
inline void aoSELF(AoFrame& f, int, int a, int b, int c) {
    f.good &= f.rk(c) == readKey && f.r[b] == receiverValue;
    f.r[a+1] = f.r[b];
    f.r[a] = readMethod;
}
inline bool aoCALL(AoFrame& f, int, int a, int slots, int results) {
    f.good &= f.r[a] == readMethod && f.r[a+1] == receiverValue && slots == 2 && results == -1;
    f.r[a] = 10;
    f.r[a+1] = 11;
    f.top = a+2;
    return false;
}
inline void aoSETLISTO(AoFrame& f, int, int a, int offset) {
    f.good &= f.r[a] == tableValue && offset == 0 && f.top-a-1 == 5;
    for (int i = 0; i < f.top-a-1; ++i) f.list[i] = f.r[a+1+i];
    f.top = 9;
}
inline int aoRETURN(AoFrame& f, int, int a, int b) {
    f.slot.close();
    f.result = b == 1 ? nil : f.r[a];
    return returned;
}

#include "lua50_flow.inc"
} // namespace citrogx::test::lua50_flow

namespace citrogx::test {
inline bool lua50FlowContract() {
    using namespace lua50_flow;
    static_assert(sizeof(aoEntries) / sizeof(aoEntries[0]) == 5);
    const auto run = [](AoFrame& f, unsigned id) {
        const auto& e = aoEntries[id];
        lua50::Shape shape{e.nups, e.params, e.vararg, e.stack, e.constants, e.children,
                           {aoPattern + e.offset, static_cast<unsigned>(e.count)}};
        if (lua50::find<AoFrame>(aoEntries, aoPattern, shape) != &e) return false;
        ++shape.children;
        if (lua50::find<AoFrame>(aoEntries, aoPattern, shape)) return false;
        return e.run(f, 0) == returned && f.good;
    };
    AoFrame root{}, outer{}, inner{};
    root.k[0] = 2;
    if (!run(root, 4) || root.registrations != 3 || root.slot.open() ||
        root.captured[0] != &root.slot || root.slot.value() != 2) return false;
    outer.r[0] = 7;
    outer.up[0] = root.captured[0];
    if (!run(outer, 2) || outer.captured[0] != &root.slot ||
        outer.captured[1] != &outer.slot || outer.slot.open()) return false;
    inner.up[0] = outer.captured[0];
    inner.up[1] = outer.captured[1];
    inner.r[0] = 3;
    if (!run(inner, 3) || inner.result != 12 || root.slot.value() != 5) return false;
    if (!run(inner, 3) || inner.result != 15 || root.slot.value() != 8) return false;

    AoFrame sum{}, pack{};
    sum.r[0] = tableValue;
    if (!run(sum, 0) || sum.result != 12 || sum.iterations != 4) return false;
    pack.r[0] = receiverValue;
    pack.r[1] = 3;
    pack.r[2] = 0;
    pack.k[0] = 2;
    pack.k[1] = readKey;
    return run(pack, 1) && pack.result == tableValue && pack.list[0] == textValue &&
           pack.text[0] == '3' && pack.text[1] == '0' && pack.list[1] == -9 &&
           pack.list[2] == falseValue && pack.list[3] == 10 && pack.list[4] == 11;
}
} // namespace citrogx::test
