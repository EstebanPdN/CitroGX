#include "frame.hpp"
#include <cstdio>

int main() {
    using namespace citrogx::lua50_demo;
    AoFrame frame{};
    if (!loadScore(frame)) return 1;
    frame.regs[0] = 20;
    if (aoEntries[1].run(frame, 0) != AO_RETURN) return 1;
    std::printf("%d\n", frame.result);
    return frame.result == 42 ? 0 : 1;
}
