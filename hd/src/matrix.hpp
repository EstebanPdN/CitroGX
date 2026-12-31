// The few matrix operations the renderer needs.
#ifndef WW_RENDER_MATRIX_HPP
#define WW_RENDER_MATRIX_HPP

#include "render/render.hpp"

#include <cmath>

namespace render {

constexpr Matrix kUnit{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};

inline Matrix product(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int i = 0; i < 3; ++i) {
        const float x = a.m[i][0], y = a.m[i][1], z = a.m[i][2];
        for (int j = 0; j < 4; ++j) r.m[i][j] = x * b.m[0][j] + y * b.m[1][j] + z * b.m[2][j];
        r.m[i][3] += a.m[i][3];
    }
    return r;
}
inline Matrix middle(const Matrix& a, const Matrix& b) {
    Matrix r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j) r.m[i][j] = (a.m[i][j] + b.m[i][j]) * 0.5f;
    return r;
}
// Weight of the previous pose. The usual halfway operation stays bit
// identical on both console models.
inline Matrix poseAt(const Matrix& now, const Matrix& before, float previous) {
    if (previous == .5f) return middle(now, before);
    Matrix r;
    const float current = 1.f - previous;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            r.m[i][j] = now.m[i][j] * current + before.m[i][j] * previous;
    return r;
}
// Of any matrix that does not flatten space; false if it does.
inline bool inverse(const Matrix& a, Matrix& r) {
    const auto& m = a.m;
    const float c0 = m[1][1] * m[2][2] - m[1][2] * m[2][1], c1 = m[1][2] * m[2][0] - m[1][0] * m[2][2], c2 = m[1][0] * m[2][1] - m[1][1] * m[2][0];
    const float d = m[0][0] * c0 + m[0][1] * c1 + m[0][2] * c2;
    if (!(std::fabs(d) > 1e-20f)) return false;
    const float s = 1 / d;
    r.m[0][0] = c0 * s, r.m[0][1] = (m[0][2] * m[2][1] - m[0][1] * m[2][2]) * s, r.m[0][2] = (m[0][1] * m[1][2] - m[0][2] * m[1][1]) * s;
    r.m[1][0] = c1 * s, r.m[1][1] = (m[0][0] * m[2][2] - m[0][2] * m[2][0]) * s, r.m[1][2] = (m[0][2] * m[1][0] - m[0][0] * m[1][2]) * s;
    r.m[2][0] = c2 * s, r.m[2][1] = (m[0][1] * m[2][0] - m[0][0] * m[2][1]) * s, r.m[2][2] = (m[0][0] * m[1][1] - m[0][1] * m[1][0]) * s;
    for (int i = 0; i < 3; ++i) r.m[i][3] = -(r.m[i][0] * m[0][3] + r.m[i][1] * m[1][3] + r.m[i][2] * m[2][3]);
    return true;
}
inline void apply(const Matrix& a, const float* p, float* r) {
    for (int i = 0; i < 3; ++i) r[i] = a.m[i][0] * p[0] + a.m[i][1] * p[1] + a.m[i][2] * p[2] + a.m[i][3];
}

// The view halfway between two views: its direction halfway, square again, and its eye halfway.
inline Matrix viewAt(const Matrix& a, const Matrix& b, const Matrix& ib, float previous) {
    Matrix ia;
    if (!inverse(a, ia)) return b;
    Matrix r = poseAt(b, a, previous);
    const auto unit = [](float* v) {
        const float s = 1 / std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        v[0] *= s, v[1] *= s, v[2] *= s;
    };
    float *x = r.m[0], *y = r.m[1], *z = r.m[2];
    unit(z);
    const float d = y[0] * z[0] + y[1] * z[1] + y[2] * z[2];
    for (int i = 0; i < 3; ++i) y[i] -= d * z[i];
    unit(y);
    const float side = x[0] * (y[1] * z[2] - y[2] * z[1]) + x[1] * (y[2] * z[0] - y[0] * z[2]) + x[2] * (y[0] * z[1] - y[1] * z[0]) < 0 ? -1.f : 1.f;
    x[0] = side * (y[1] * z[2] - y[2] * z[1]), x[1] = side * (y[2] * z[0] - y[0] * z[2]), x[2] = side * (y[0] * z[1] - y[1] * z[0]);
    float e[3];
    for (int i=0;i<3;++i)
        e[i]=previous==.5f ? (ia.m[i][3]+ib.m[i][3])*.5f
                           : ia.m[i][3]*previous+ib.m[i][3]*(1.f-previous);
    for (int i = 0; i < 3; ++i) r.m[i][3] = -(r.m[i][0] * e[0] + r.m[i][1] * e[1] + r.m[i][2] * e[2]);
    return r;
}
inline Matrix halfwayView(const Matrix& a, const Matrix& b, const Matrix& ib) {
    return viewAt(a, b, ib, .5f);
}
inline Matrix halfwayView(const Matrix& a, const Matrix& b) {
    Matrix ib;
    return inverse(b, ib) ? halfwayView(a, b, ib) : b;
}

} // namespace render

#endif // WW_RENDER_MATRIX_HPP
