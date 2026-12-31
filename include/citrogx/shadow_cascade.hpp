#pragma once
#include "citrogx/render.hpp"
#include <algorithm>
#include <cmath>
#include <array>
#include <span>

namespace citrogx::shadow {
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

// The same pair can be used for two or three resolutions. When the
// endpoints match, issue a single draw. Otherwise draw base first.
enum class Map { Near, Middle, Far };
struct Selection {
    Map base, detail;
    float weight;
};

inline Selection select(const Cascade& split, const Matrix& grid,
                        const float (&triangle)[3][3], float middleScale=1.f) {
    const float near=split.triangle(grid,triangle);
    if (near==1) return {Map::Near,Map::Near,1};
    const bool middle=middleScale>1 && split.inner*middleScale>=split.outer &&
                      std::isfinite(middleScale);
    if (near>0) return {middle ? Map::Middle : Map::Far, Map::Near, near};
    if (middle) {
        const Cascade next{split.inner*middleScale,split.outer*middleScale};
        const float mid=next.triangle(grid,triangle);
        if (mid==1) return {Map::Middle,Map::Middle,1};
        if (mid>0) return {Map::Far,Map::Middle,mid};
    }
    return {Map::Far,Map::Far,1};
}

// Keep a small patch in the light-space copy even when the subject is
// behind the camera. The caller supplies intervals in the same space.
inline void includeSubject(float (&window)[2][2], const float (&point)[2], float half) {
    for (unsigned axis=0;axis<2;++axis) {
        window[axis][0]=std::min(window[axis][0],point[axis]-half);
        window[axis][1]=std::max(window[axis][1],point[axis]+half);
    }
}

// Pack opaque depth-writing triangles by a caller-defined source and
// weight bucket. Output must be disjoint and live until the GPU retires
// the draw. Preserve order within each bucket and skip key 255.
template<unsigned Buckets, class Emit>
bool group(std::span<const std::uint16_t> indices, std::span<const std::uint8_t> keys,
           std::span<std::uint16_t> out, Emit emit) {
    static_assert(Buckets>0 && Buckets<=255);
    if (indices.size()%3 || indices.size()/3!=keys.size()) return false;
    std::array<std::size_t,Buckets> count{}, cursor{};
    for (auto k:keys) {
        if (k==255) continue;
        if (k>=Buckets) return false;
        count[k]+=3;
    }
    std::size_t size=0;
    for (unsigned k=0;k<Buckets;++k) {
        cursor[k]=size;
        size+=count[k];
    }
    if (size>out.size()) return false;
    for (std::size_t i=0;i<keys.size();++i) {
        const auto k=keys[i];
        if (k==255) continue;
        std::copy_n(indices.begin()+3*i,3,out.begin()+cursor[k]);
        cursor[k]+=3;
    }
    for (unsigned k=0;k<Buckets;++k)
        if (count[k]) emit(k,out.subspan(cursor[k]-count[k],count[k]));
    return true;
}

// Project the entire caster, including the part on the other side of the
// viewport. Pass finite bounds and nonnegative half-extents.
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

// Align one light-space axis with the projection of world Z. Using the
// azimuth of the sun instead makes the whole grid spin near the zenith.
// Pass a normalized ray with a downward Y component bounded away from zero.
inline void stationaryGrid(const float* ray, float* right, float* up) {
    const float x=ray[0], y=ray[1], z=ray[2];
    const float r=1.f/std::sqrt(x*x+y*y);
    right[0]=-y*r; right[1]=x*r; right[2]=0;
    up[0]=right[1]*z; up[1]=-right[0]*z; up[2]=right[0]*y-right[1]*x;
}

// Local coordinates, relative to the shape origin, to offsets from the
// subject in the light's plane. Translation is relative before projection
// to retain precision on islands far from the world's origin.
inline Matrix receiver(const Matrix& sun, const Matrix& model, const float* origin, const float* focus) {
    Matrix m{};
    float at[3];
    for (unsigned i=0;i<3;++i) {
        const auto& r=model.m[i];
        at[i]=r[0]*origin[0]+r[1]*origin[1]+r[2]*origin[2]+r[3];
    }
    for (unsigned i=0; i<2; ++i) {
        const float* r = sun.m[i];
        for (unsigned j=0; j<3; ++j)
            m.m[i][j] = r[0]*model.m[0][j] + r[1]*model.m[1][j] + r[2]*model.m[2][j];
        m.m[i][3] = r[0]*(at[0]-focus[0]) + r[1]*(at[1]-focus[1]) + r[2]*(at[2]-focus[2]);
    }
    return m;
}

// Draw the far surface first. Use the same vertices, pose and cutout
// for the near pass. This operation leaves the caller's surface intact
// on rejection. The caller can omit a pass at either weight endpoint.
inline bool overlay(Surface& near, float weight) {
    using namespace native;
    auto& p=near.pixel;
    const auto test=Compare((p.depth>>4)&7);
    if (!(weight>=0 && weight<=1) || near.marks!=Marks::None ||
        p.operation!=kBlending || (p.blend!=kCover && p.blend!=kNoBlend) ||
        !(p.depth&1) || !(p.depth&kWriteDepth) || !(p.depth&kWriteColor) ||
        (test!=Compare::Greater && test!=Compare::GreaterEqual)) return false;
    p.depth=depthWord(Compare::Equal,p.depth&(kWriteColor|kWriteAlpha));
    const auto f=Factor::ConstantAlpha, g=Factor::OneMinusConstantAlpha;
    p.blend=blendWord(f,g,p.blend==kCover ? Factor::Zero : f,g);
    // A reused surface may carry a Doom blend constant. This pass owns its alpha.
    near.blendColor = 0;
    near.blendAlpha = std::uint8_t(weight * 255 + .5f);
    return true;
}
} // namespace citrogx::shadow
