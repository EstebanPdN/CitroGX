#include "render/alpha_mask.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using namespace native;
int main() {
    Registers c{};
    Look beam{};
    beam.flags=LookLitAlpha;
    beam.stageCount=1;
    beam.stage[0].source=0xe3;
    beam.stage[0].combiner=1;
    beam.select[3]=3;
    beam.high[3]=P_Konst+3;
    for (int opacity=0;opacity<=255;++opacity) {
        c.konst[0][3]=opacity;
        assert(transparentLook(beam,c)==!opacity);
    }
    c.konst[0][3]=0;
    for (auto flag:{LookFogInPrimary,LookWarp,LookAlphaDropped,LookApproximate}) {
        Look changed=beam;
        changed.flags|=flag;
        assert(!transparentLook(changed,c));
    }
    for(unsigned i=1;i<8;++i) {
        Look changed=beam;
        changed.stage[0].operand=i<<12;
        assert(!transparentLook(changed,c));
        changed=beam;
        changed.stage[0].combiner|=i<<16;
        assert(!transparentLook(changed,c));
    }
    std::mt19937 rng(77);
    unsigned skipped=0;
    for(unsigned i=0;i<80000;++i) {
        for(auto& col:c.color) for(auto& x:col) x=std::int16_t(rng());
        for(auto& col:c.konst) for(auto& x:col) x=rng()%3?rng():0;
        Look l=beam;
        l.high[3]=rng()%P_Count;
        l.low[3]=i%3?rng()%P_Count:0;
        l.select[3]=rng()%5;
        if (i%2) {
            l.stage[0].source|=14u<<16;
            l.stage[0].constant[3]=rng()%P_Count;
        }
        if (!transparentLook(l,c)) continue;
        ++skipped;
        std::uint8_t table[P_Count];
        std::fill_n(table,P_Count,255);
        parametersOf(l,c,table);
        for(int v=0;v<256;++v) {
            const int t=l.select[3]==4?255:v;
            const int src=(i%2)?table[l.stage[0].constant[3]]:
                (int(table[l.high[3]])*t + int(table[l.low[3]])*(255-t))/255;
            assert(!src);
        }
    }
    assert(skipped>1000);
    std::printf("%u transparent material cases, all 256 vertex alphas safe\n",skipped);
}
