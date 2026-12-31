// What the CPU's picture of the scenery calls hidden must not be seen: every point of such a thing is looked up along its
// own ray against all triangles. Also that it does find most of what is hidden.
#include "veil.hpp"

#include <cstdio>
#include <memory>
#include <random>
#include <vector>

using namespace render;
struct V { float x, y, z; };
static V operator-(V a, V b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

int main() {
    std::mt19937 rng(7);
    std::uniform_real_distribution<float> u(0, 1);
    unsigned asked = 0, hidden = 0, really = 0, wrong = 0, beside = 0, outside = 0;
    auto veil = std::make_unique<Veil>();
    for (int scene = 0; scene < 240; ++scene) {
        // The eye looks down -z over a floor with walls; one unit is as in the game
        std::vector<V> v;
        std::vector<std::uint16_t> index;
        const auto wall = [&](V o, V a, V b, int n) { // Both sides, as a net of n x n like the rooms'
            for (int i = 0; i < n; ++i) for (int j = 0; j < n; ++j) {
                const auto at = [&](int s, int t) { const float p = float(s) / n, q = float(t) / n; return V{o.x + a.x * p + b.x * q, o.y + a.y * p + b.y * q, o.z + a.z * p + b.z * q}; };
                const std::uint16_t k = std::uint16_t(v.size());
                for (V c : {at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)}) v.push_back(c);
                for (int c : {0, 1, 2, 0, 2, 3}) index.push_back(std::uint16_t(k + c));
            }
        };
        wall({-20000, -200, 500}, {40000, 0, 0}, {0, 0, -30000}, 8);
        for (int w = 0; w < 6; ++w) {
            const float z = -300 - 6000 * u(rng), x = (u(rng) - .5f) * 6000, turn = u(rng) * 3.f, wide = 300 + 3000 * u(rng);
            wall({x, -200, z}, {wide * std::cos(turn), 0, wide * std::sin(turn)}, {0, 200 + 1500 * u(rng), 0}, 1 + w % 4);
        }
        Matrix view = kUnit;
        const float tilt = (u(rng) - .7f) * .6f;
        view.m[1][1] = std::cos(tilt), view.m[1][2] = -std::sin(tilt), view.m[2][1] = std::sin(tilt), view.m[2][2] = std::cos(tilt);
        const float n = 10, f = 60000, tall = 1 / std::tan(.52f);
        const float p[4][4]{{tall * 3 / 5, 0, 0, 0}, {0, tall, 0, 0}, {0, 0, -n / (f - n), -f * n / (f - n)}, {0, 0, -1, 0}};
        veil->look(view, p);
        if (!veil->good()) { std::puts("not good"); return 1; }
        veil->cover(view, reinterpret_cast<const std::uint8_t*>(v.data()), sizeof(V), index.data(), unsigned(index.size()), false);
        veil->finish();
        for (int thing = 0; thing < 200; ++thing) {
            const float half[3]{10 + 150 * u(rng), 10 + 150 * u(rng), 10 + 150 * u(rng)};
            const float at[3]{(u(rng) - .5f) * 8000, -200 + half[1] * (2 * u(rng) - .5f) * 2, -400 - 9000 * u(rng)};
            const bool said = veil->hides(view, at, half, 1);
            ++asked, hidden += said;
            // What a pixel could show of it: points all over the box that lie in the picture
            unsigned open = 0, inside = 0;
            float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f; // Of what is open, in pixels
            for (int s = 0; s < 400; ++s) {
                float q[3];
                for (int k = 0; k < 3; ++k) q[k] = at[k] + half[k] * (2 * u(rng) - 1);
                const int side = s % 3;
                q[side] = at[side] + (s & 1 ? half[side] : -half[side]);
                float e[3];
                apply(view, q, e);
                if (-e[2] < n || std::fabs(e[0] * p[0][0]) > -e[2] || std::fabs(e[1] * p[1][1]) > -e[2]) continue;
                ++inside;
                bool blocked = false;
                const V d{q[0], q[1], q[2]}; // The eye is at 0
                for (std::size_t t = 0; t < index.size() && !blocked; t += 3) {
                    const V a = v[index[t]], ab = v[index[t + 1]] - a, ac = v[index[t + 2]] - a, h = cross(d, ac);
                    const float det = dot(ab, h);
                    if (std::fabs(det) < 1e-9f) continue;
                    const V o{-a.x, -a.y, -a.z};
                    const float r = dot(o, h) / det;
                    if (r < 0 || r > 1) continue;
                    const V g = cross(o, ab);
                    const float w = dot(d, g) / det, far = dot(ac, g) / det;
                    blocked = w >= 0 && r + w <= 1 && far > 0 && far < 1;
                }
                if (!blocked) {
                    const float x = e[0] * p[0][0] / -e[2] * 200, y = e[1] * p[1][1] / -e[2] * 120;
                    ++open, x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
                }
            }
            float seen[3];           // Beside the picture: then no point of it may lie in it
            apply(view, at, seen);
            float around[3];
            for (unsigned i = 0; i < 3; ++i) around[i] = std::fabs(view.m[i][0]) * half[0] + std::fabs(view.m[i][1]) * half[1] + std::fabs(view.m[i][2]) * half[2];
            const bool away = veil->beside(seen, around);
            beside += away, outside += !inside, wrong += away && inside;
            if (!inside) continue;
            really += !open;
            // Through a slit of less than a pixel nothing can be seen
            if (said && open && x1 - x0 >= 1 && y1 - y0 >= 1) { ++wrong; if (wrong < 5) std::printf("scene %d: %u of %u points open\n", scene, open, inside); }
        }
    }
    std::printf("%u found beside the picture of %u that are\n", beside, outside);
    std::printf("%u asked, %u hidden, %u really hidden, %u wrong\n", asked, hidden, really, wrong);
    // A veil that never says anything is never wrong. It has to find most of both.
    return wrong || hidden * 4 < really * 3 || beside * 4 < outside * 3;
}
