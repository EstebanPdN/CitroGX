#pragma once
#include "render/render.hpp"

namespace render {
enum class Fence : unsigned { Icon, Tint, Storage, Count };
struct FenceTimes {
    struct Item { unsigned count, totalUs, peakUs; };
    Item item[unsigned(Fence::Count)]{};
};
#ifdef __3DS__
bool waitForResource(unsigned step, Fence source);
FenceTimes collectFenceTimes(bool begin);
#else
inline bool waitForResource(unsigned step, Fence) { return waitDrawn(step); }
#endif
}
