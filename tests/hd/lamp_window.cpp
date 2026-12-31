// Verify conservative light bounds with both LCD projections and a cropped view.
#include "lamp_window.hpp"
#include <cassert>
#include <cstdio>
#include <random>

int main() {
    using namespace render;
    std::mt19937 g(92461);
    const auto unit=[&] {return std::uniform_real_distribution<float>(-1.f,1.f)(g);};
    unsigned checked=0,empty=0,clipped=0;
    for (int t=0;t<24000;++t) {
        float window[]{float(g()%32),float(g()%19),float(320+g()%49),float(180+g()%36)};
        const int x=g()%150,y=g()%70,width=250-g()%125,height=165-g()%60;
        ScissorEntry area{};
        area.x=x;area.y=y;area.width=width;area.height=height;
        const float r=1+std::fabs(unit())*900;
        LampWindow lamps;
        float view[2][3],p[2][4][4]{};
        for (int i=0;i<2;++i) {
            for (int j=0;j<3;++j) view[i][j]=unit()*2000.f;
            p[i][0][0]=1.4f+unit();p[i][1][1]=2+unit();
            p[i][0][2]=unit()*.2f;p[i][1][2]=unit()*.2f;
            if (t%9) p[i][3][2]=-1;
            else p[i][3][3]=1200.f;
            lamps.include(p[i],view[i],r);
        }
        const bool draw=lamps.intersect(window,area);
        if (!draw) ++empty;
        else {
            assert(area.x>=x && area.y>=y && area.x+area.width<=x+width && area.y+area.height<=y+height);
            if (area.width<width || area.height<height) ++clipped;
        }
        for (int i=0;i<2;++i) for (int j=0;j<65;++j) {
            double pos[3];
            for (int k=0;k<3;++k) pos[k]=view[i][k]+r*(j<8 ? (j&(1<<k)?-1:1) : unit());
            const auto axis=[&](int a){
                const auto& v=p[i][a];
                return pos[0]*v[0]+pos[1]*v[1]+pos[2]*v[2]+v[3];
            };
            const double w=axis(3);
            if (!(w>0) || std::fabs(axis(0))>w || std::fabs(axis(1))>w) continue;
            const double u=window[0]+window[2]*.5*(1.+axis(0)/w);
            const double v=window[1]+window[3]*.5*(1.-axis(1)/w);
            if (u<x || v<y || u>=x+width || v>=y+height) continue;
            assert(draw && u>=area.x && v>=area.y && u<area.x+area.width && v<area.y+area.height);
            ++checked;
        }
    }
    assert(checked>10000 && empty>1000 && clipped>1000);
    std::printf("Lamp footprint: %u visible points retained, %u empty pairs, %u cropped\n",checked,empty,clipped);
}
