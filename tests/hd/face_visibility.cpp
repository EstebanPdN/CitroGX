// Conservative back-face and sub-cluster tests in world-space units.
#include "face_visibility.hpp"
#include <cassert>
#include <cstdio>
#include <random>
int main() {
    using namespace render;
    using namespace render::visibility;
    std::mt19937 gen(314159);
    std::uniform_real_distribution<float> v(-4000,4000), small(-1.f,1.f);
    unsigned hiddenCount=0, checks=0;
    for(unsigned t=0;t<24000;++t) {

        float p[16][3][3];
        for (unsigned j=0;j<16;++j) {
            for(auto& point:p[j]) for(float& s:point) s=v(gen);

        }

        for (const auto& tri:p) {

            if (!hidden(kUnit,tri)) continue;
            ++hiddenCount;
            for (int k=0;k<6;++k) {
                double x[3],y[3],z[3];
                for (int a=0;a<3;++a) {
                    x[a]=double(tri[1][a])-tri[0][a];
                    y[a]=double(tri[2][a])-tri[0][a];
                    z[a]=double(tri[0][a])-18*small(gen);
                }
                assert((x[1]*y[2]-x[2]*y[1])*z[0]+(x[2]*y[0]-x[0]*y[2])*z[1]+(x[0]*y[1]-x[1]*y[0])*z[2]<0);
                ++checks;
            }
        }
    }
    const float seen[][3]={{-10,-10,-400},{0,10,-400},{10,-10,-400}};
    assert(!hidden(kUnit,seen));
    float p[4][4]{};
    assert(!perspective(kUnit,p));
    p[3][2]=-1.f; p[0][0]=p[1][1]=1.f;
    assert(perspective(kUnit,p));
    Matrix mirror=kUnit; mirror.m[0][0]=-1.f;
    assert(!perspective(mirror,p));
    p[3][3]=1.f;
    assert(!perspective(kUnit,p));
    assert(hiddenCount>50000 && hiddenCount<200000);
    std::printf("%u triangles properly rejected for %u camera offsets, camera checks OK\n",hiddenCount,checks);
}
