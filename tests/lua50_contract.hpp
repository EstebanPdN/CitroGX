#pragma once
#include "../examples/lua50/frame.hpp"

namespace citrogx::test {
inline bool lua50NativeContract() {
    using namespace citrogx::lua50_demo;
    static_assert(sizeof(aoEntries) / sizeof(aoEntries[0]) == 2);
    static_assert(sizeof(aoPattern) / sizeof(aoPattern[0]) == 12);
    const auto& entry = aoEntries[1];
    if (entry.count != 9 || entry.stack != 3 || entry.params != 1 || entry.offset != 3) return false;
    std::uint32_t key = 0;
    for (int i = 0; i < entry.count; ++i) key = key * 33u + aoPattern[entry.offset + i];
    if (entry.key != key) return false;

    AoFrame frame{};
    if (!loadScore(frame)) return false;
    frame.regs[0] = -1;
    frame.suspend = true;
    if (entry.run(frame, 0) != AO_RETURN || frame.result != 0 || frame.resume != 0) return false;

    frame.regs[0] = 20;
    if (entry.run(frame, 0) != AO_CALL || frame.resume != 7 || frame.regs[2] != 21) return false;
    frame.regs[1] = 42;
    if (entry.run(frame, frame.resume) != AO_RETURN || frame.result != 42) return false;
    if (entry.run(frame, 2) != AO_BAD_PC || entry.run(frame, -1) != AO_BAD_PC) return false;

    frame.suspend = false;
    frame.constants[2] = 3;
    frame.regs[0] = 4;
    if (entry.run(frame, 0) != AO_RETURN || frame.result != 14) return false;
    frame.constants[1] = 0;
    return entry.run(frame, 0) == AO_BAD_PC;
}
} // namespace citrogx::test
