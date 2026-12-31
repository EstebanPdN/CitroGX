// Draw 4,000 generated bands as the GPU does, by the middles of the pixels, before and after thin::widen().
#include "citrogx/thin_band.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace citrogx;
struct V { float x, y, z; };
constexpr int kWide = 400, kHigh = 240;
constexpr float kFocus = 1.7f;                                    // Half the height at a distance of 1 is 1 / this

static void onScreen(V p, float& x, float& y) { // The eye is in the origin and looks along -z
    x = kWide / 2 + p.x / -p.z * kFocus * kHigh / 2, y = kHigh / 2 + p.y / -p.z * kFocus * kHigh / 2;
}
static float turn(const float* a, const float* b, const float* c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); }
static void fill(std::vector<char>& to, const V& a, const V& b, const V& c) {
    float p[3][2]; onScreen(a, p[0][0], p[0][1]), onScreen(b, p[1][0], p[1][1]), onScreen(c, p[2][0], p[2][1]);
    const int from[2]{int(std::floor(std::min({p[0][0], p[1][0], p[2][0]}))), int(std::floor(std::min({p[0][1], p[1][1], p[2][1]})))};
    const int end[2]{int(std::ceil(std::max({p[0][0], p[1][0], p[2][0]}))), int(std::ceil(std::max({p[0][1], p[1][1], p[2][1]})))};
    for (int y = std::max(from[1], 0); y < std::min(end[1], kHigh); ++y)
        for (int x = std::max(from[0], 0); x < std::min(end[0], kWide); ++x) {
            const float at[2]{x + .5f, y + .5f};
            const float u = turn(p[0], p[1], at), v = turn(p[1], p[2], at), w = turn(p[2], p[0], at);
            if ((u >= 0 && v >= 0 && w >= 0) || (u <= 0 && v <= 0 && w <= 0)) to[y * kWide + x] = 1;
        }
}
// Of the steps along the band, how many have a pixel within one of it.
static float covered(const std::vector<char>& picture, const std::vector<V>& middle) {
    int have = 0, all = 0;
    for (std::size_t i = 1; i < middle.size(); ++i)
        for (float u = 0; u < 1; u += .02f) {
            float a[2], b[2]; onScreen(middle[i - 1], a[0], a[1]), onScreen(middle[i], b[0], b[1]);
            const int x = int(a[0] + (b[0] - a[0]) * u), y = int(a[1] + (b[1] - a[1]) * u);
            if (x < 1 || y < 1 || x >= kWide - 1 || y >= kHigh - 1) continue;
            ++all, have += picture[y * kWide + x] != 0;
        }
    return all ? float(have) / all : 1;
}

int main() {
    std::mt19937 random(7);
    const auto any = [&](float from, float to) { return std::uniform_real_distribution<float>(from, to)(random); };
    const thin::Lens lens{{0, 0, 0}, {0, 0, -1}, 2 / (kFocus * kHigh)};
    int wrong = 0, bands = 0, changed = 0;
    float worstBefore = 1, before = 0, after = 0;
    for (int n = 0; n < 4000; ++n) {
        const float depth = any(300, 9000), width = any(.05f, 1.2f) * depth * lens.pixel, bend = any(-.4f, .4f);
        const float way = any(0, 6.283f), lie = any(0, 3.14159f);
        std::vector<V> middle, edge[2], wide[2]; std::vector<float> strong;
        V at{any(-.6f, .6f) * depth, any(-.3f, .3f) * depth, -depth};
        for (int i = 0; i < 12; ++i) {
            const float a = way + bend * i, go = depth * .03f;
            const V dir{std::cos(a), std::sin(a), 0}, side{-std::sin(a) * std::cos(lie), std::cos(a) * std::cos(lie), std::sin(lie)};
            middle.push_back(at);
            for (int k = 0; k < 2; ++k) {
                const float w = (k ? -.5f : .5f) * width;
                edge[k].push_back({at.x + side.x * w, at.y + side.y * w, at.z + side.z * w});
            }
            at.x += dir.x * go, at.y += dir.y * go;
        }
        wide[0] = edge[0], wide[1] = edge[1];
        bool did = false;
        for (std::size_t i = 0; i < middle.size(); ++i) {
            const std::size_t p = i ? i - 1 : 0;
            const float along[3]{middle[p + 1].x - middle[p].x, middle[p + 1].y - middle[p].y, middle[p + 1].z - middle[p].z};
            const float s = thin::widen(wide[0][i], wide[1][i], along, lens);
            if (!(s >= thin::kFaintest - 1e-4f && s <= 1)) ++wrong;
            if (s < 1) did = true;
            const V m{(wide[0][i].x + wide[1][i].x) / 2, (wide[0][i].y + wide[1][i].y) / 2, (wide[0][i].z + wide[1][i].z) / 2};
            if (std::fabs(m.x - middle[i].x) + std::fabs(m.y - middle[i].y) + std::fabs(m.z - middle[i].z) > depth * 1e-3f) ++wrong; // It stays in its place
        }
        std::vector<char> one(kWide * kHigh), two(kWide * kHigh);
        for (std::size_t i = 1; i < middle.size(); ++i) {
            fill(one, edge[0][i - 1], edge[0][i], edge[1][i]), fill(one, edge[0][i - 1], edge[1][i], edge[1][i - 1]);
            fill(two, wide[0][i - 1], wide[0][i], wide[1][i]), fill(two, wide[0][i - 1], wide[1][i], wide[1][i - 1]);
        }
        const float a = covered(one, middle), b = covered(two, middle);
        ++bands, changed += did, before += a, after += b, worstBefore = std::min(worstBefore, a);
        if (width / (depth * lens.pixel) > .3f && b < .9f) ++wrong;
    }
    // Wide bands, and such as run at the eye, stay as they are.
    for (int n = 0; n < 1000; ++n) {
        V a{any(-50, 50), any(-50, 50), any(-900, -100)}, b = a, c = a, d; b.y += 20, d = b;
        const float along[3]{any(1, 5), 0, 0};
        if (thin::widen(a, b, along, lens) != 1 || a.y != c.y || b.y != d.y) ++wrong;
        V e{.01f, 0, -500}, f{-.01f, 0, -500}; const float at[3]{0, 0, -1};
        if (thin::widen(e, f, at, lens) != 1) ++wrong;
        V g{0, 0, -500}, h = g; const float x[3]{1, 0, 0};
        thin::widen(g, h, x, lens);
        if (g.y != h.y) ++wrong;                                  // Nothing stays nothing
    }
    // The check has to see the fault that it is for, and its correction.
    if (before / bands > .6f || after / bands < .9f || changed < bands / 2) ++wrong;
    std::printf("%d bands, %d made wider: %.0f %% of their length was drawn, %.0f %% is; %d wrong\n", bands, changed, 100 * before / bands, 100 * after / bands, wrong);
    return wrong != 0;
}
