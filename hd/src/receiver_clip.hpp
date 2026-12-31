#pragma once
#include "frustum.hpp"
#include <cmath>
#include <algorithm>

namespace render::visibility {
// One conservative set of side planes for both LCD pictures. All coordinates
// use the local vertex origin. A verdict is reusable only when the saved
// half-spaces still contain both frusta over this entire cluster.
struct SidePlanes {
    float edge[4][4]{};
    unsigned sides{};

    static float dot(const float* p,const float* a) {
        return p[0]*a[0]+p[1]*a[1]+p[2]*a[2]+p[3];
    }
    static float support(const float* p,const float* e) {
        return std::fabs(p[0])*e[0]+std::fabs(p[1])*e[1]+std::fabs(p[2])*e[2];
    }
    static float excursion(const float* a,const float* b,const float* c,const float* e) {
        const float change[4]{a[0]-b[0],a[1]-b[1],a[2]-b[2],a[3]-b[3]};
        return dot(change,c)+support(change,e);
    }
    static float guard(const float* a,const float* c,const float* e) {
        const float size[3]{std::fabs(c[0])+e[0],std::fabs(c[1])+e[1],std::fabs(c[2])+e[2]};
        return 6.f+.001f*(std::fabs(a[3])+support(a,size));
    }
    bool contains(const Frustum::Planes& eye,const float* c,const float* e) const {
        for (unsigned i=0; i<4; ++i) {
            if (!(sides&(1u<<i))) continue;
            if (!(excursion(eye[i],edge[i],c,e) <= -guard(eye[i],c,e))) return false;
        }
        return true;
    }
    // The added distance gives the camera room to move without rebuilding
    // the mask. Precision padding is independent of that reuse allowance.
    void set(const Frustum::Planes& first,const Frustum::Planes* second,
             const float* c,const float* e) {
        sides=0;
        for (unsigned i=0; i<4; ++i) {
            auto* r=edge[i];
            const auto* a=first[i];
            float pad=guard(a,c,e);
            if (second) {
                const auto* b=(*second)[i];
                pad=std::max(pad,excursion(b,a,c,e)+guard(b,c,e));
            }
            const float radius=support(a,e);
            std::copy(a,a+4,r);
            r[3]+=pad+28.f+radius*.04f;
            if (dot(r,c)<radius) sides|=1u<<i;
        }
    }
    bool outside(const float (&p)[3][3]) const {
        for (unsigned i=0; i<4; ++i) {
            if (!(sides&(1u<<i))) continue;
            const auto* r=edge[i];
            if (dot(r,p[0])<0 && dot(r,p[1])<0 && dot(r,p[2])<0) return true;
        }
        return false;
    }
};
}
