#pragma once
#include "render/render.hpp"
#include "render/native_format.h"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace render::shadow {
// UV bounds of the actual silhouette. PICA draws that image from the
// current pose once for both views. Filtering, edge bias and rounding
// can expand the footprint, so the clip is deliberately conservative.
struct Window {
    float left{}, right{1}, top{}, bottom{1};
    float lowSum{}, highSum{2}, lowDiff{-1}, highDiff{1};
    unsigned diagonals{};
};
struct Bounds {
    float left{1}, right{}, top{1}, bottom{};
    float lowSum{2}, highSum{}, lowDiff{1}, highDiff{-1};
    unsigned remaining=42000;
    template<bool diagonal=false>
    bool collect(const native::Model& model, unsigned shapeIndex, const Pose& pose, const float view[][4]) {
        if (shapeIndex>=model.shapeCount || pose.eye || !pose.now) return false;
        const auto* base=reinterpret_cast<const std::uint8_t*>(&model);
        const auto& s=reinterpret_cast<const native::Shape*>(base+model.shapes)[shapeIndex];
        const bool skin=s.flags&native::ShapeSkin;
        if ((!skin && s.matrixKind) || s.stride<(skin ? 20u : 12u) || s.indexCount>remaining) return false;
        remaining-=s.indexCount;
        const auto* indices=reinterpret_cast<const std::uint16_t*>(base+s.indices);
        const auto* table=reinterpret_cast<const std::uint16_t*>(base+model.matrixTable);
        const auto* groups=reinterpret_cast<const native::Group*>(base+model.groups)+s.firstGroup;
        for(unsigned k=0;k<s.groupCount;++k) {
            const auto& group=groups[k];
            const unsigned slots=skin ? group.matrixCount : 1;
            if (!slots || slots>native::kGroupMatrices || group.firstIndex>s.indexCount ||
                group.indexCount>s.indexCount-group.firstIndex) return false;
            float uv[native::kGroupMatrices][2][4];
            for (unsigned j=0;j<slots;++j) {
                const unsigned id=table[group.firstMatrix+j];
                if (id>=pose.count) return false;
                const auto& world=pose.now[id].m;
                for (unsigned axis=0;axis<2;++axis) {
                    const auto* v=view[axis];
                    auto* r=uv[j][axis];
                    for (unsigned i=0;i<4;++i) r[i]=v[0]*world[0][i]+v[1]*world[1][i]+v[2]*world[2][i];
                    r[3]+=v[3];
                    if (!skin) r[3]+=r[0]*s.origin[0]+r[1]*s.origin[1]+r[2]*s.origin[2];
                }
            }
            // The common single-palette mesh may refer to one vertex
            // many times. Including unused vertices is conservative.
            const bool unique=s.groupCount==1 && s.vertexCount<group.indexCount;
            const unsigned visits=unique ? s.vertexCount : group.indexCount;
            for(unsigned i=0;i<visits;++i) {
                const unsigned id=unique ? i : indices[group.firstIndex+i];
                if (id>=s.vertexCount) return false;
                const auto* p=base+s.vertices+id*s.stride;
                unsigned j=0;
                if (skin) {
                    std::uint16_t off;
                    std::memcpy(&off,p+18,2);
                    if (off%3 || off>=3*slots) return false;
                    j=off/3;
                }
                float xyz[3];std::memcpy(xyz,p,sizeof xyz);
                const auto axis=[&](unsigned a) {
                    const auto* r=uv[j][a];
                    return r[0]*xyz[0]+r[1]*xyz[1]+r[2]*xyz[2]+r[3];
                };
                const float u=axis(0), v=axis(1);
                if (!(std::fabs(u)<64 && std::fabs(v)<64)) return false;
                left=std::min(left,u); right=std::max(right,u);
                top=std::min(top,v); bottom=std::max(bottom,v);
                if constexpr (diagonal) {
                    lowSum=std::min(lowSum,u+v); highSum=std::max(highSum,u+v);
                    lowDiff=std::min(lowDiff,u-v); highDiff=std::max(highDiff,u-v);
                }
            }
        }
        return true;
    }
    Window padded(unsigned resolution) const {
        if (!(left<right && top<bottom) || !resolution) return {};
        const float w=4.f/resolution;
        Window r{std::max(0.f,left-w),std::min(1.f,right+w),std::max(0.f,top-w),std::min(1.f,bottom+w)};
        if (lowSum<highSum && lowDiff<highDiff) {
            // A movement of one texel along each axis can change a sum
            // or difference by two. Pad the rotated limits accordingly.
            r.lowSum=lowSum-2*w; r.highSum=highSum+2*w;
            r.lowDiff=lowDiff-2*w; r.highDiff=highDiff+2*w;
            if (r.lowSum>r.left+r.top+w) r.diagonals|=1;
            if (r.highSum<r.right+r.bottom-w) r.diagonals|=2;
            if (r.lowDiff>r.left-r.bottom+w) r.diagonals|=4;
            if (r.highDiff<r.right-r.top-w) r.diagonals|=8;
        }
        return r;
    }
};

// Clip a convex receiver already limited to the atlas rectangle. The
// original triangle has at most 3+4+4 vertices after all eight cuts.
// Use the unmodified polygon if numerical noise or the vertex budget
// would make the extra clipping too expensive.
template<class Corner>
int trimCorners(const Window& w, Corner* src, int count, int& spare) {
    if (!w.diagonals || count<3 || count>7) return count;
    Corner tmp[2][12];
    const Corner* in=src;
    int size=count;
    unsigned buffer=0;
    const float edge[]{w.lowSum,w.highSum,w.lowDiff,w.highDiff};
    for (unsigned k=0;k<4;++k) {
        if (!(w.diagonals & (1u<<k))) continue;
        auto distance=[&](const Corner& p) {
            const float a=(k&2) ? p.s-p.t : p.s+p.t;
            return k&1 ? edge[k]-a : a-edge[k];
        };
        int next=0;
        auto* out=tmp[buffer];
        for (int i=0;i<size;++i) {
            const auto& a=in[i];
            const auto& b=in[i+1<size ? i+1 : 0];
            const float da=distance(a),db=distance(b);
            if (next>10) return count;
            if (da>=0) out[next++]=a;
            if ((da>0 && db<0) || (da<0 && db>0)) {
                const float t=da/(da-db);
                out[next++]={a.x+(b.x-a.x)*t,a.y+(b.y-a.y)*t,a.z+(b.z-a.z)*t,
                             a.s+(b.s-a.s)*t,a.t+(b.t-a.t)*t};
            }
        }
        if (next<3) return 0;
        if (next>11) return count;
        size=next;
        in=out;
        buffer^=1;
    }
    if (size>count+spare) return count;
    spare-=std::max(size-count,0);
    std::copy_n(in,size,src);
    return size;
}
}
