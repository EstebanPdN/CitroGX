#pragma once
#include "render/native_format.h"

namespace native {
// A mix of C0 and K0 by the colour of the vertices. A C0 of its own can instead be the colour of a whole effect, with the
// vertices and the images only for how much it hides.
constexpr bool paintedMix(const Look& look) {
    for (unsigned c = 0; c < 3; ++c)
        if (look.select[c] >= 3 || look.high[c] != P_Konst + c || (look.low[c] != P_Color + c && look.low[c] != P_Sum + c)) return false;
    return true;
}
} // namespace native
