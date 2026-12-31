#pragma once
#include "record.hpp"
#include <algorithm>
#include <cmath>

namespace render {
// The lamp's two attenuation textures are defined in view space. Enclose
// their full cube before projecting. A corner behind the eye must never
// invert the rectangle or discard the part visible in the other picture.
struct LampWindow {
    float low[2]{1,1},high[2]{-1,-1};
    void include(const float (&p)[4][4], const float* center,float reach) {
        const float distance=std::max({std::fabs(center[0]),std::fabs(center[1]),std::fabs(center[2])});
        const float radius=reach*1.05f+2.f+distance*.002f;
        float a[3],b[3];
        for (unsigned axis=0;axis<3;++axis) {
            const auto& row=p[axis==2 ? 3 : axis];
            const float d=row[0]*center[0]+row[1]*center[1]+row[2]*center[2]+row[3];
            const float r=radius*(std::fabs(row[0])+std::fabs(row[1])+std::fabs(row[2]));
            a[axis]=d-r;
            b[axis]=d+r;
        }
        if (b[2]<=0) return;
        float from[2],to[2];
        for (unsigned i=0;i<2;++i) {
            from[i]=a[i]>=0 ? a[i]/b[2] : a[2]>0 ? a[i]/a[2] : -1.f;
            to[i]=b[i]<=0 ? b[i]/b[2] : a[2]>0 ? b[i]/a[2] : 1.f;
            if (from[i]>1.025f || to[i]<-1.025f) return;
        }
        for (unsigned i=0;i<2;++i) {
            low[i]=std::min(low[i],std::max(-1.f,from[i]));
            high[i]=std::max(high[i],std::min(1.f,to[i]));
        }
    }
    bool intersect(const float (&window)[4],ScissorEntry& result) const {
        if (low[0]>high[0] || low[1]>high[1] || !result.width || !result.height) return false;
        const float x=window[2]*.5f,y=window[3]*.5f;
        const int left=std::max<int>(result.x,int(std::floor(window[0]+x*(1+low[0])))-3);
        const int top=std::max<int>(result.y,int(std::floor(window[1]+y*(1-high[1])))-3);
        const int right=std::min<int>(result.x+result.width,int(std::ceil(window[0]+x*(1+high[0])))+3);
        const int bottom=std::min<int>(result.y+result.height,int(std::ceil(window[1]+y*(1-low[1])))+3);
        if (right<=left || bottom<=top) return false;
        result.x=left; result.y=top;
        result.width=right-left; result.height=bottom-top;
        return true;
    }
};
}
