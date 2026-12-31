// A four-stage threshold mask, used for example by the barrier in Hyrule.
#pragma once
#include "render/parameters.hpp"

namespace native {

// Static ingredients of a compiled look. Restrict this to parameters that
// cannot be recomputed by lighting and fog in the middle of a draw.
constexpr bool zeroParameter(std::uint8_t index, const Registers& c) {
    if (index==P_Zero) return true;
    if (index>=P_Color && index<P_Konst)
        return std::uint8_t(c.color[(index-P_Color)/4][index%4])==0;
    if (index>=P_Konst && index<P_Fog)
        return c.konst[(index-P_Konst)/4][index%4]==0;
    if (index>=P_Sum && index<P_Dim)
        return c.color[(index-P_Sum)/4][index%4]<=0;
    return false;
}

// A disabled searchlight still submits the volume of the beam. Its last
// stage takes the interpolated alpha, with both endpoints set to zero.
// The caller separately checks blending, depth writes and stencil.
constexpr bool transparentLook(const Look& look,const Registers& c) {
    if (!look.stageCount || look.stageCount>6 ||
        (look.flags & (LookFogInPrimary|LookAlphaDropped|LookApproximate|LookWarp))) return false;
    const LookStage& last=look.stage[look.stageCount-1];
    if ((last.combiner>>16) || ((last.operand>>12)&15) || (last.scale>>16)) return false;
    const unsigned source=(last.source>>16)&15;
    if (source==14) return zeroParameter(last.constant[3],c);
    return !source && zeroParameter(look.high[3],c) &&
           (look.select[3]==4 || zeroParameter(look.low[3],c));
}

// The first stage adds two texels, saturates, then multiplies by A1.
// Its alpha cannot exceed A1. The second subtracts A2 from that alpha
// into red. If this is zero, doubling red and multiplying by the buffered
// alpha in the last two stages can only give zero. Check the compiled
// operands, since the same textures can be used with different formulas.
constexpr bool emptyAlphaMask(const Look& look, const Registers& colors) {
    if (look.stageCount != 4) return false;
    const auto& s = look.stage;
    if ((s[0].combiner >> 16) != 9 || (s[0].scale >> 16) ||
        (s[0].source >> 24) != 14 || (s[0].operand >> 20) ||
        s[0].constant[3] != P_Color + 7) return false;
    if ((s[1].combiner & 15) != 5 || (s[1].source & 255) != 0xEF ||
        (s[1].operand & 255) != 0x22 || s[1].constant[3] != P_Color + 11) return false;
    if ((s[2].combiner >> 16) != 2 || (s[2].source >> 16 & 255) != 0xFF ||
        (s[2].operand >> 12 & 255) != 0x22) return false;
    if ((s[3].combiner >> 16) != 1 || (s[3].source >> 20 & 15) != 15 ||
        (s[3].operand >> 16 & 15)) return false;
    return std::uint8_t(colors.color[1][3]) <= std::uint8_t(colors.color[2][3]);
}

} // namespace native
