#pragma once

#include "render/native_format.h"
#include "render/render.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace render::lamps {
// Light attenuation is zero outside the cube of the two lookup textures.
// Work in the exact local coordinates of the vertex attributes. Retain the
// entire triangle unless one half-space separates it from BOTH pictures.
struct Volume {
    float local[3][4]{};
    float radius[3]{};

    static bool finite(float x) {
        return (std::bit_cast<std::uint32_t>(x)&0x7fffffff) < 0x49800000u;
    }
    static float dot(const float* m,const float* p) {
        return m[0]*p[0]+m[1]*p[1]+m[2]*p[2]+m[3];
    }
    static float support(const float* m,const float* extent) {
        return std::fabs(m[0])*extent[0]+std::fabs(m[1])*extent[1]+std::fabs(m[2])*extent[2];
    }
    static float excursion(const float* m,const float* n,const float* c,const float* e) {
        float delta[4];
        for (unsigned i=0;i<4;++i) delta[i]=m[i]-n[i];
        return std::fabs(dot(delta,c))+support(delta,e);
    }
    bool set(const Matrix& view, const float* lamp, float reach, const float* c, const float* e) {
        if (!finite(reach) || reach<=1.f) return false;
        float scale[3];
        for (unsigned axis=0;axis<3;++axis) {
            if (!finite(c[axis]) || !finite(e[axis]) || e[axis]<0.f || !finite(lamp[axis])) return false;
            scale[axis]=std::fabs(c[axis])+e[axis];
        }
        for (unsigned axis=0;axis<3;++axis) {
            const auto& row=view.m[axis];
            for (unsigned j=0;j<4;++j) {
                if (!finite(row[j])) return false;
                local[axis][j]=row[j];
            }
            local[axis][3]-=lamp[axis];
            // Account for binary24 conversion and cancellation in both
            // dot products, even with a large view-space translation.
            const float magnitude=support(row,scale)+std::fabs(row[3])+std::fabs(lamp[axis]);
            radius[axis]=reach*1.01f+3.f+magnitude/512.f;
        }
        return true;
    }
    bool contains(const Volume& next,const float* c,const float* e) const {
        for (unsigned axis=0;axis<3;++axis) {
            const float delta=excursion(local[axis],next.local[axis],c,e);
            if (!(next.radius[axis]+delta+1.f<=radius[axis])) return false;
        }
        return true;
    }
    void expand(const Volume* other,const float* c,const float* e) {
        for (unsigned axis=0;axis<3;++axis) {
            if (other) {
                const float d=excursion(local[axis],other->local[axis],c,e);
                radius[axis]=std::max(radius[axis],other->radius[axis]+d);
            }
            radius[axis]+=std::min(95.f,12.f+.10f*radius[axis]);
        }
    }
    unsigned code(const float* p) const {
        unsigned bits=0;
        for (unsigned axis=0;axis<3;++axis) {
            const float d=dot(local[axis],p);
            if (d>radius[axis]) bits|=1u<<(axis*2);
            else if (d< -radius[axis]) bits|=2u<<(axis*2);
        }
        return bits;
    }
};

struct Mask {
    static constexpr unsigned words=(native::kClusterTriangles+31)/32;
    const std::uint16_t* indices{};
    const native::Shape* shape{};
    unsigned size{};
    Volume box;
    std::uint32_t outside[words]{};
    unsigned dropped{};

    bool stale(const std::uint16_t* src,const native::Shape& s,unsigned n,const Volume& first,
               const Volume* second,const float* c,const float* e) const {
        return indices!=src || shape!=&s || size!=n || !box.contains(first,c,e) ||
               (second && !box.contains(*second,c,e));
    }

    bool make(const std::uint16_t* src,const std::uint8_t* vertices,const native::Shape& s,unsigned n,
              const Volume& first,const Volume* second,const float* c,const float* e) {
        indices=nullptr;
        if (!n || n%3 || n>3*native::kClusterTriangles || s.stride<12) return false;
        box=first;
        box.expand(second,c,e);
        std::fill_n(outside,words,0u);
        dropped=0;
        for (unsigned i=0;i<n;i+=3) {
            unsigned common=63;
            for (unsigned j=0;j<3 && common;++j) {
                const unsigned id=src[i+j];
                if (id>=s.vertexCount) return false;
                float p[3];
                std::memcpy(p,vertices+id*s.stride,sizeof p);
                common&=box.code(p);
            }
            if (common) {
                const unsigned triangle=i/3;
                outside[triangle/32]|=1u<<(triangle&31);
                ++dropped;
            }
        }
        shape=&s;
        size=n;
        indices=src;
        return true;
    }
    bool culled(unsigned n) const { return outside[n>>5] & (1u<<(n&31)); }
};
} // namespace render::lamps
