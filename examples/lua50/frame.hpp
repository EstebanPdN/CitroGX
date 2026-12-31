#pragma once
#include <cstdint>

// A small application adapter for the root and function in score.lua.
// The constants and callback live in the application, outside the generator.
namespace citrogx::lua50_demo {
enum { AO_BAD_PC = -1, AO_RETURN = 0, AO_CALL = 1, doubleValue = 2 };

struct AoFrame {
    int regs[3]{};
    int constants[3]{0, doubleValue, 1};
    int registered{-1};
    int result{};
    int action{};
    int resume{};
    bool suspend{};
};

struct AoEntry {
    std::uint32_t key, offset;
    std::uint8_t nups, params, vararg, stack;
    std::uint16_t constants, children;
    int count;
    int (*run)(AoFrame&, int);
};

inline int operand(const AoFrame& frame, int index) {
    return index < 0 ? frame.constants[-1 - index] : frame.regs[index];
}

inline void aoStep(AoFrame&, int) {}

inline void aoCLOSURE(AoFrame& frame, int, int dest, int child) {
    frame.regs[dest] = child;
}

inline void aoSETGLOBAL(AoFrame& frame, int, int src, int key) {
    if (key == 0) frame.registered = frame.regs[src];
}

inline bool aoLT(AoFrame& frame, int, int expected, int left, int right) {
    return (operand(frame, left) < operand(frame, right)) == expected;
}

inline void aoGETGLOBAL(AoFrame& frame, int, int dest, int key) {
    frame.regs[dest] = frame.constants[key];
}

inline void aoLOADK(AoFrame& frame, int, int dest, int index) {
    frame.regs[dest] = frame.constants[index];
}

inline void aoADD(AoFrame& frame, int, int dest, int left, int right) {
    frame.regs[dest] = operand(frame, left) + operand(frame, right);
}

inline bool aoTAILCALL(AoFrame& frame, int next, int reg, int slots, int results) {
    if (frame.regs[reg] != doubleValue || slots != 2 || results != -1) {
        frame.action = AO_BAD_PC;
        return true;
    }
    if (frame.suspend) {
        frame.action = AO_CALL;
        frame.resume = next;
        return true;
    }
    frame.regs[reg] = 2 * frame.regs[reg + 1];
    return false;
}

inline int aoRETURN(AoFrame& frame, int, int reg, int slots) {
    if (slots == 1) return AO_RETURN;
    if (slots != 0 && slots != 2) return AO_BAD_PC;
    frame.result = frame.regs[reg];
    return AO_RETURN;
}

#include "lua50_generated.inc"

inline bool loadScore(AoFrame& frame) {
    return aoEntries[0].run(frame, 0) == AO_RETURN && frame.registered == 0;
}
} // namespace citrogx::lua50_demo
