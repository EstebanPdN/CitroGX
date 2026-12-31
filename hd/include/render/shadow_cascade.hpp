#pragma once
#include <algorithm>
#include <cmath>

namespace render::shadow {
// Coordinates are relative to the tracking point, measured in map widths.
// Reserve room for a cached origin up to drift widths behind the subject,
// plus the clear rim, the normal offset, filtering and texel snapping.
struct Cascade {
    float inner, outer;
    constexpr bool fits(float drift, float padding) const {
        return inner >= 0 && inner < outer && drift >= 0 && padding >= 0 &&
               outer + drift + padding <= .5f;
    }
    constexpr float nearWeight(float extent) const {
        if (extent <= inner) return 1;
        if (!(extent < outer)) return 0;
        const float t=(outer-extent)/(outer-inner);
        return t*t*(3-2*t);
    }
    // The near pass can replace the far pass only if the whole primitive
    // fits. The maximum of an affine axis occurs at a corner, even for a
    // long diagonal triangle with its centre beside the tracking point.
    template<class Matrix>
    float triangle(const Matrix& grid,const float (&p)[3][3]) const {
        float extent=0;
        for (unsigned i=0;i<2;++i) {
            const auto* r=grid.m[i];
            for (const auto& v:p) {
                const float x=std::fabs(r[0]*v[0]+r[1]*v[1]+r[2]*v[2]+r[3]);
                if (!(x<outer)) return 0;
                extent=std::max(extent,x);
            }
        }
        return nearWeight(extent);
    }
};

// Project the entire caster, including the part on the other side of the
// viewport. Missing or invalid bounds are not grounds to reject a draw.
template<class Matrix>
bool overlaps(const Matrix& light,const float* center,const float* extent,const float (&window)[2][2]) {
    for (unsigned i=0;i<2;++i) {
        const auto* r=light.m[i];
        const float c=r[0]*center[0]+r[1]*center[1]+r[2]*center[2]+r[3];
        const float w=std::fabs(r[0])*extent[0]+std::fabs(r[1])*extent[1]+std::fabs(r[2])*extent[2];
        if (c+w<window[i][0] || c-w>window[i][1]) return false;
    }
    return true;
}
}
