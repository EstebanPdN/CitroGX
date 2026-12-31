#pragma once
#include <cstdint>

namespace render::device {
// Diagnostic runs only. From HID sampling to the first contributing
// upper-screen image, and to the final pose. Neither is a touch IRQ time.
struct Delay {
    unsigned count{};
    float total{},peak{};
    void add(float ms) {
        ++count;
        total+=ms;
        if (peak<ms) peak=ms;
    }
    float mean() const { return count ? total/count : 0.f; }
};
struct InputTimes { Delay earliest, first, complete; };

void sampledControls(std::uint64_t tick);
void associateControls(unsigned picture, unsigned count);
InputTimes inputTimes();
} // namespace render::device
