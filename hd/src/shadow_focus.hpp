#pragma once

#include "matrix.hpp"
#include "render/native_format.h"
#include "render/shadow_cascade.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace render::shadow {
// Keep one light grid at every zoom. The cache may lag the focus by up to
// 20% of the radius. Leave room for that motion, bias and bilinear reads.
constexpr float radius = 640.f;
constexpr float middleRadius = 2800.f;
constexpr float limit = 0.38f;
constexpr Cascade cascade{.25f,limit};
static_assert(cascade.fits(.1f, 6.f/512));
enum class Coverage { Outside, Partial, Inside };

// Align one light-space axis with the projection of world Z. Using the
// azimuth of the sun instead makes the whole grid spin near the zenith.
// The sun's vertical component is bounded away from zero by the sky code.
inline void stationaryGrid(const float* ray, float* right, float* up) {
    const float x=ray[0], y=ray[1], z=ray[2];
    const float r=1.f/std::sqrt(x*x+y*y);
    right[0]=-y*r; right[1]=x*r; right[2]=0;
    up[0]=right[1]*z; up[1]=-right[0]*z; up[2]=right[0]*y-right[1]*x;
}

// A small reversal at the boundary must not switch a whole triangle
// between the animated and static maps every frame. Track continuously
// outside this band. Restart at room changes and camera cuts.
inline void follow(float (&focus)[3], const float* person, bool continuous) {
    constexpr float band = 16.f;
    for (unsigned i = 0; i < 3; ++i)
        if (std::fabs(person[i] - focus[i]) > radius * 0.2f) continuous = false;
    for (unsigned i = 0; i < 3; ++i)
        focus[i] = continuous ? std::clamp(focus[i], person[i]-band, person[i]+band) : person[i];
}

// Include the subject even when neither camera endpoint covers it.
// Coordinates are in the cached light projection, not centred on zero.
inline void includeSubject(float& low, float& high, float at, float half) {
    low = std::min(low, at - half);
    high = std::max(high, at + half);
}

// How a large upright face is looked up. Floors and small faces: always as usual, each on its own would cost a draw.
// `None`: it gets nothing from the light, whatever a map says. The normals of a smooth wall go on over its edges, and a face
// that the light only grazes gets some of it at its corners. Such a face left without any had hard edges among its
// neighbours: dark patches on cliffs and rocks. So the corners' normals tell where there are some (native::Vertex's, or the
// room's stream), with the face's own only where there are none.
// The others: the light runs along it more than its normals say. One pixel of the map is many pixels deep there, and with the
// step that is right for its smooth normals it threw a shadow on itself: stripes, nets, an edge like a saw. It gets the first
// of `slopeStep` that is enough for the face itself. Not more: what is nearer to a wall than the step throws no shadow on it,
// and with the longest one for all of them the logs of Mother and Child Isles had none.
enum class Lookup : unsigned { Usual, None, Slope };
constexpr unsigned kSlopes = 3;
constexpr Lookup slope(unsigned n) { return Lookup(unsigned(Lookup::Slope) + n); }
constexpr float grazing = 0.05f;
// In pixels of a map, c being how straight the light falls: how far out of its surface a place is looked up (Painter::sunward,
// leastStep + flatStep (1 - c)^2), and how far it has to be. The four pixels that are read lie up to 1.4 away from it.
constexpr float leastStep = 1, flatStep = 10, slopeStep[kSlopes]{5, 9, 16}, around = 1.5f;
constexpr float step(float c) { return leastStep + flatStep * (1 - c) * (1 - c); }
// Smooth walls under a light from above have corners at just that angle: which of them became dark depended on the light of the
// place before. By their normals only what gets nothing at all is left out.
constexpr float unseen = 0.015f;
inline Lookup lookup(const Matrix& model, const float (&p)[3][3], const float* ray, const std::int16_t* const* normals = nullptr) {
    const auto edge = [&](unsigned i, unsigned n) {
        const auto& r = model.m[i];
        return r[0]*(p[n][0]-p[0][0]) + r[1]*(p[n][1]-p[0][1]) + r[2]*(p[n][2]-p[0][2]);
    };
    // Clockwise vertices. Work with edges to preserve precision at sea.
    const float ax = edge(0,2), ay = edge(1,2), az = edge(2,2);
    const float bx = edge(0,1), by = edge(1,1), bz = edge(2,1);
    const float x = ay*bz-az*by, y = az*bx-ax*bz, z = ax*by-ay*bx;
    const float sq = x*x+y*y+z*z, away = x*ray[0]+y*ray[1]+z*ray[2];
    constexpr float minCross = 64.f * 64.f;
    if (sq < minCross*minCross || y*y >= x*x+z*z) return Lookup::Usual;
    if (!normals && (away >= 0 || away*away < grazing*grazing*sq)) return Lookup::None;
    const float own = away < 0 ? -away/std::sqrt(sq) : 1, needed = around*std::sqrt(1 - std::min(own*own, 1.f))/std::max(own, 1e-3f);
    const auto far = [&](float c) {
        if (step(c) >= needed) return Lookup::Usual;
        unsigned n = 0;
        while (n + 1 < kSlopes && slopeStep[n] < needed) ++n;
        return slope(n);
    };
    if (!normals) return far(own);
    float most = -1;
    for (unsigned n = 0; n < 3; ++n) {
        float toward = 0;
        for (unsigned i = 0; i < 3; ++i) toward -= ray[i]*(model.m[i][0]*normals[n][0] + model.m[i][1]*normals[n][1] + model.m[i][2]*normals[n][2]);
        most = std::max(most, toward/native::kNormalOne);
    }
    if (most <= unseen) return Lookup::None;
    return far(std::min(most, 1.f));
}

// Local coordinates, relative to the shape origin, to offsets from the
// subject in the light's plane. Translation is relative before projection
// to retain precision on islands far from the world's origin.
inline Matrix receiver(const Matrix& sun, const Matrix& model, const float* origin, const float* focus) {
    Matrix m{};
    float at[3];
    apply(model,origin,at);
    for (unsigned i=0; i<2; ++i) {
        const float* r = sun.m[i];
        for (unsigned j=0; j<3; ++j)
            m.m[i][j] = r[0]*model.m[0][j] + r[1]*model.m[1][j] + r[2]*model.m[2][j];
        m.m[i][3] = r[0]*(at[0]-focus[0]) + r[1]*(at[1]-focus[1]) + r[2]*(at[2]-focus[2]);
    }
    return m;
}

inline Coverage bounds(const Matrix& m, const float* center, const float* extent, float margin = limit) {
    bool complete = true;
    for (unsigned i=0; i<2; ++i) {
        const float* r = m.m[i];
        const float d = std::fabs(r[0]*center[0]+r[1]*center[1]+r[2]*center[2]+r[3]);
        const float w = std::fabs(r[0])*extent[0] + std::fabs(r[1])*extent[1] + std::fabs(r[2])*extent[2];
        if (d-w > margin) return Coverage::Outside;
        complete &= d+w <= margin;
    }
    return complete ? Coverage::Inside : Coverage::Partial;
}

inline bool inside(const Matrix& m, const float* p) {
    for (unsigned i=0; i<2; ++i) {
        const float* r = m.m[i];
        if (std::fabs(r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3]) > limit) return false;
    }
    return true;
}
} // namespace render::shadow
