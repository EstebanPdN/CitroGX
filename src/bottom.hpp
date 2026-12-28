// The console and the software device use the same layout and lifetime for the second LCD.
#ifndef CITROGX_BOTTOM_HPP
#define CITROGX_BOTTOM_HPP

#include "device.hpp"
#include <3ds.h>
#include <utility>

namespace citrogx::device {

constexpr unsigned kLcdBuffers = 3;
constexpr unsigned kRow = 256; // Pad each 240-pixel row for texture access.
constexpr unsigned kBottomBytes = kRow * kBottomWidth * 4;
constexpr unsigned kBottomLcdBytes = kScreenHeight * kBottomWidth * 3;

struct Bottom {
    Target target{};
    void *color{}, *depth{}, *lcd[kLcdBuffers]{};
    int shown = -1;

    bool allocate(int topShown) {
        color = vramAllocAt(kBottomBytes, VRAM_ALLOC_A);
        depth = vramAllocAt(kBottomBytes, VRAM_ALLOC_B);
        if (!color || !depth) {
            return false;
        }
        // A top-only run can advance the top ring while the bottom LCD still reads its old slot.
        if (shown >= 0 && topShown >= 0 && shown != topShown) {
            std::swap(lcd[shown], lcd[topShown]);
            shown = topShown;
        }
        for (auto& p : lcd) {
            if (!p && !(p = vramAlloc(kBottomLcdBytes))) {
                return false;
            }
        }
        target = {osConvertVirtToPhys(color), osConvertVirtToPhys(depth), kRow, kBottomWidth};
        return true;
    }

    void release() {
        for (int i = 0; i < int(kLcdBuffers); ++i) {
            if (i != shown && lcd[i]) {
                vramFree(lcd[i]);
                lcd[i] = nullptr;
            }
        }
        if (color) {
            vramFree(color);
        }
        if (depth) {
            vramFree(depth);
        }
        color = depth = nullptr;
        target = {};
    }
};

} // namespace citrogx::device
#endif
