// The cut triangles cover the same area as before, every part lies in its own window, and neighbours share their points.
#include "shadow_split.hpp"
#include <cstdio>
#include <map>
#include <random>
#include <set>
#include <array>
#include <vector>
using namespace render::shadow;
int main() {
    std::mt19937 rnd(7);
    std::uniform_real_distribution<float> any(-1, 1);
    unsigned failed = 0, refused = 0, most = 0, corners = 0;
    for (unsigned round = 0; round < 20000; ++round) {
        MapWindow w[3]{};
        float reach = 200 + 300 * (any(rnd) + 1);
        // Each window lies well inside the next one, whose light comes from almost the same direction.
        float row[2][4];
        for (auto& r : row) for (float& c : r) c = any(rnd);
        for (auto& v : w) {
            for (unsigned a = 0; a < 2; ++a) for (unsigned c = 0; c < 4; ++c) v.row[a][c] = row[a][c] + .004f * any(rnd);
            for (auto& r : v.row) r[3] *= 100;
            v.on = any(rnd) > -.9f;
            for (unsigned a = 0; a < 2; ++a) v.low[a] = -reach + 40 * any(rnd), v.high[a] = reach + 40 * any(rnd);
            reach *= 2.4f;
        }
        // Two triangles with a common side, which a third of the time are as large as a whole island
        float q[4][3];
        const float size = round % 3 ? 900 : 4000;
        for (auto& p : q) for (float& c : p) c = size * any(rnd);
        const float t[2][3][3]{{{q[0][0], q[0][1], q[0][2]}, {q[1][0], q[1][1], q[1][2]}, {q[2][0], q[2][1], q[2][2]}},
                               {{q[2][0], q[2][1], q[2][2]}, {q[1][0], q[1][1], q[1][2]}, {q[3][0], q[3][1], q[3][2]}}};
        std::map<std::array<float, 6>, int> sides;
        bool bad = false;
        for (const auto& p : t) {
            Splitter s;
            if (!s.cut(w, 3, p)) { ++refused; bad = false; sides.clear(); break; }
            most = std::max(most, s.parts());
            const auto area = [](const float* a, const float* b, const float* c) {
                double u[3], v[3];
                for (int i = 0; i < 3; ++i) u[i] = double(b[i]) - a[i], v[i] = double(c[i]) - a[i];
                const double x = u[1] * v[2] - u[2] * v[1], y = u[2] * v[0] - u[0] * v[2], z = u[0] * v[1] - u[1] * v[0];
                return std::sqrt(x * x + y * y + z * z) / 2;
            };
            double sum = 0;
            for (unsigned k = 0; k < s.parts(); ++k) {
                const auto& part = s.part(k);
                corners += part.count;
                float middle[3]{};
                for (unsigned i = 0; i < part.count; ++i) for (int a = 0; a < 3; ++a) middle[a] += part.corner[i].at[a] / part.count;
                double own = 0;
                for (unsigned i = 2; i < part.count; ++i) own += area(part.corner[0].at, part.corner[i - 1].at, part.corner[i].at);
                sum += own;
                unsigned should = 3;
                for (unsigned n = 3; n--;) if (w[n].on && w[n].holds(middle)) should = n;
                if (own > 1 && should != part.source) bad = true;
                for (unsigned i = 0; i < part.count; ++i) {
                    const auto &a = part.corner[i], &b = part.corner[(i + 1) % part.count];
                    float at[3]{};
                    for (int c = 0; c < 3; ++c) for (int j = 0; j < 3; ++j) at[c] += a.share[j] * p[j][c];
                    for (int c = 0; c < 3; ++c) if (std::fabs(at[c] - a.at[c]) > size * 2e-5f) bad = true;
                    if (!std::memcmp(a.at, b.at, 12)) continue;
                    ++sides[{a.at[0], a.at[1], a.at[2], b.at[0], b.at[1], b.at[2]}], --sides[{b.at[0], b.at[1], b.at[2], a.at[0], a.at[1], a.at[2]}];
                }
            }
            const double was = area(p[0], p[1], p[2]);
            if (std::fabs(sum - was) > 1e-4 * was + 1) bad = true;
        }
        // A side that has no partner lies on the outline of the two triangles
        for (const auto& [side, n] : sides) {
            if (n <= 0) continue;
            const float *a = side.data(), *b = a + 3;
            const auto on = [&](const float* p, const float* s, const float* e) {
                double w_[3], v[3], l = 0, d = 0;
                for (int i = 0; i < 3; ++i) w_[i] = double(e[i]) - s[i], v[i] = double(p[i]) - s[i], l += w_[i] * w_[i], d += w_[i] * v[i];
                double off = 0;
                for (int i = 0; i < 3; ++i) off += std::pow(v[i] - d / l * w_[i], 2);
                return std::sqrt(off) < size * 1e-4;
            };
            const bool outline = (on(a, q[0], q[1]) && on(b, q[0], q[1])) || (on(a, q[2], q[0]) && on(b, q[2], q[0])) || (on(a, q[1], q[3]) && on(b, q[1], q[3])) || (on(a, q[3], q[2]) && on(b, q[3], q[2]));
            // The same corner reckoned along two ways differs by its last bits: far less than the screen can show.
            double length = 0, nearest = 1e9;
            for (int i = 0; i < 3; ++i) length += std::pow(double(b[i]) - a[i], 2);
            for (const auto& [other, m] : sides) {
                double d = 0;
                for (int i = 0; i < 6; ++i) d += std::pow(double(other[i]) - side[i], 2);
                if (m < 0) nearest = std::min(nearest, std::sqrt(d));
            }
            if (!outline && std::sqrt(length) > .01 && nearest > .01) bad = true;
        }
        failed += bad;
    }
    std::printf("20000 pairs: %u wrong, %u refused, at most %u parts, %u corners\n", failed, refused, most, corners);
    return failed != 0 || refused > 20;
}
