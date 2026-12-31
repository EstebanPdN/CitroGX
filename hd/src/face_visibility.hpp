#pragma once
#include "matrix.hpp"
#include <cmath>
#include <algorithm>

namespace render::visibility {
// The perspective divide preserves the winding of a front-facing
// triangle. Test in view space before the divide. Reject only when
// the ray is well away from grazing for every eye in a small ball.
// Thin and degenerate triangles stay on the hardware path.
constexpr float hold=32.f;
inline bool perspective(const Matrix& view, const float (&p)[4][4]) {
    if (!(p[3][2]<-.5f && p[0][0]*p[1][1]>0.f && p[3][0]==0 && p[3][1]==0 &&
          p[3][3]==0 && p[0][1]==0 && p[1][0]==0)) return false;
    const auto& a=view.m;
    const float det=a[0][0]*(a[1][1]*a[2][2]-a[1][2]*a[2][1])-
                    a[0][1]*(a[1][0]*a[2][2]-a[1][2]*a[2][0])+
                    a[0][2]*(a[1][0]*a[2][1]-a[1][1]*a[2][0]);
    return det>.99f && det<1.01f;
}
inline bool hidden(const Matrix& at, const float (&p)[3][3]) {
    float v[3], a[3], b[3];
    for (unsigned j=0;j<3;++j) {
        const auto* r=at.m[j];
        const auto diff=[&](unsigned k) {
            return r[0]*(p[k][0]-p[0][0])+r[1]*(p[k][1]-p[0][1])+r[2]*(p[k][2]-p[0][2]);
        };
        a[j]=diff(1); b[j]=diff(2);
        v[j]=r[0]*p[0][0]+r[1]*p[0][1]+r[2]*p[0][2]+r[3];
    }
    const float x=a[1]*b[2]-a[2]*b[1], y=a[2]*b[0]-a[0]*b[2], z=a[0]*b[1]-a[1]*b[0];
    const float dot=x*v[0]+y*v[1]+z*v[2];
    if (dot>=0) return false; // Clockwise faces remain visible in the port.
    const float square=x*x+y*y+z*z;
    if (square<400.f) return false;
    const float length=a[0]*a[0]+a[1]*a[1]+a[2]*a[2]+b[0]*b[0]+b[1]*b[1]+b[2]*b[2];
    if (square<length*1.5f) return false;
    const float d2=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
    return dot*dot > square*(2.f*hold*hold + d2*.0032f);
}
inline bool close(const Matrix& back,const float (&eye)[3]) {
    const float x=back.m[0][3]-eye[0], y=back.m[1][3]-eye[1], z=back.m[2][3]-eye[2];
    return x*x+y*y+z*z < hold*hold;
}
}
