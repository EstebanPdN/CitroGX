#pragma once
#include <algorithm>

namespace render {
// A pair shares a walk, so one list can be more expensive than the
// other. Check both engines over the same eight actual presentations.
// A single late picture forces a full quiet window before retrying.
class PresentationWindow {
    struct Cost { float cpu{}, gpu{}; };
    Cost cost[8]{}, sum{};
    unsigned next{}, good{}, known{};
public:
    bool accept(float cpu,float gpu) {
        auto& out=cost[next];
        sum.cpu+=cpu-out.cpu;
        sum.gpu+=gpu-out.gpu;
        out={cpu,gpu};
        next=(next+1)&7u;
        known=cpu>0 && gpu>0 ? std::min(known+1,8u) : 0u;
        constexpr float refresh=1000.f/60;
        good=cpu>0 && gpu>0 && cpu<=refresh && gpu<=refresh ? std::min(good+1,8u) : 0u;
        return good==8 && sum.cpu<=8*.8f*refresh && sum.gpu<=8*.8f*refresh;
    }
    // Whether a picture for every refresh is within reach on average. For
    // pictures in place of a step that was not drawn: a late one costs
    // nothing there, without them the screen stands still in any case.
    bool sustains() const { return known==8 && sum.cpu<=8*14.5f && sum.gpu<=8*15.5f; }
};
} // namespace render
