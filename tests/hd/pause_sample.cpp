#include "render/pause_sample.hpp"
#include <cassert>
#include <cstdio>
using namespace render::device;
int main() {
    static std::uint8_t image[400][240][3]{};
    PauseSample s{};
    s.read(image[0][0]);
    assert(s.black==960 && !s.violet && !s.red);
    for(unsigned x=0;x<400;++x) for(auto& p:image[x]) {
        p[0]=200; p[1]=x<200?0:220;p[2]=250;
    }
    s={};
    s.read(image[0][0]);
    assert(s.violet==480 && s.black==0);
    assert(s.red==250*960 && s.blue==200*960 && s.green==220*480);
    for(auto& col:image) for(auto& p:col) p[0]=190,p[1]=5,p[2]=255;
    s={};
    s.read(image[0][0]);
    assert(s.violet==960 && !s.black);
    std::puts("LCD BGR grid distinguishes a violet frame, a partial band and a black frame");
}
