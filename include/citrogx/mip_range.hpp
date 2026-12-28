#pragma once
#include "citrogx/native_format.h"
#include <algorithm>

namespace citrogx {
// Tall ETC1 chains ending at 8 pixels wide can fetch an unrelated tile
// on PICA at grazing angles. Keep the next wider mip and its UV scale.
// Leave the uploaded chain, LOD bias and authored filter intact.
constexpr unsigned lastMip(const native::Image& t, bool protect) {
    if (t.levels<2) return 0;
    const unsigned last=std::min<unsigned>(t.levels-1,(t.maxLevel+7u)/8);
    if (!protect || t.format!=native::PixelFormat::ETC1 || t.widthLog2>=t.heightLog2) return last;
    return std::min(last,t.widthLog2>4 ? t.widthLog2-4u : 0u);
}
}
