// A small CPU comparison for Azahar and Nintendo 3DS. Both paths receive
// the same dynamic inputs and return through the same adapter ABI.
#include "frame.hpp"
#include <3ds.h>
#include <algorithm>
#include <cstdio>

namespace {
using namespace citrogx::lua50_demo;
constexpr int calls = 65536, rounds = 7;
using Run = int (*)(AoFrame&, int);

int reference(AoFrame& f, int start) {
    if (start == 7) {
        f.result = f.regs[1];
        return AO_RETURN;
    }
    if (start != 0) return AO_BAD_PC;
    if (f.regs[0] < f.constants[0]) {
        f.regs[1] = f.constants[0];
    } else {
        f.regs[1] = f.constants[1];
        f.regs[2] = f.regs[0] + f.constants[2];
        if (f.regs[1] != doubleValue) return AO_BAD_PC;
        if (f.suspend) {
            f.action = AO_CALL;
            f.resume = 7;
            return f.action;
        }
        f.regs[1] = f.regs[2] * 2;
    }
    f.result = f.regs[1];
    return AO_RETURN;
}

struct Measurement {
    u64 ticks;
    int total;
};

[[gnu::noinline]] Measurement measure(Run run) {
    AoFrame frame{};
    int total = 0;
    const u64 begin = svcGetSystemTick();
    for (int i = 0; i < calls; ++i) {
        frame.regs[0] = (i & 255) - 128;
        if (run(frame, 0) != AO_RETURN) return {0, -1};
        total += frame.result;
    }
    return {svcGetSystemTick() - begin, total};
}
} // namespace

int main() {
    gfxInitDefault();
    consoleInit(GFX_TOP, nullptr);
    bool ok = true;
    u64 samples[2][rounds]{};
    Run volatile runs[2]{aoEntries[1].run, reference};
    constexpr int expected = (calls / 256) * 128 * 129;
    for (int i = -1; i < rounds; ++i) {
        for (int order = 0; order < 2; ++order) {
            const int path = order ^ ((i + 1) & 1);
            const auto m = measure(runs[path]);
            ok = ok && m.ticks && m.total == expected;
            if (i >= 0) samples[path][i] = m.ticks;
        }
    }
    std::printf("CitroGX / Lua 5.0 native calls\n\n");
    std::printf("%d calls x %d rounds per path\n", calls, rounds);
    std::printf("Expected total per round: %d\n", expected);
    std::printf("All totals: %s\n\n", ok ? "PASS" : "FAIL");
    for (int i = 0; i < 2; ++i) {
        std::sort(samples[i], samples[i] + rounds);
        std::printf("%s median: %llu ticks\n", i ? "C++" : "AOT", samples[i][rounds / 2]);
    }
    std::printf("\nSTART to exit\n");
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    gfxExit();
    return ok ? 0 : 1;
}
