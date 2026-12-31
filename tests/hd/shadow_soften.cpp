//
// The soft edges in a map of the sun: a floor that slopes and a wall keep all of their light, an edge that runs aslant
// fades evenly over 27 units, under a roof on both sides and beside a table on the outer one. The holes of a grating are
// told apart below it, and no pattern of single pixels is left there.
#include "shadow_soften.hpp"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdio>
#include <memory>
#include <vector>

using render::shadow::Soften;
constexpr unsigned kSide = Soften::kSide;
constexpr float kDeep = 11000, kUnit = float(Soften::kNothing) / (2 * kDeep);

static unsigned place(unsigned x, unsigned y) {
    const auto spread = [](unsigned v) { return (v & 1) | (v & 2) << 1 | (v & 4) << 2; };
    return (y >> 3) * Soften::kStrip + (x >> 3) * 64 + (spread(x & 7) | spread(y & 7) << 1);
}
struct Map {
    std::vector<std::uint32_t> p = std::vector<std::uint32_t>(kSide * kSide, 0xFFFFFFFF);
    template <class Depth> explicit Map(Depth depth) {
        for (unsigned y = 1; y + 1 < kSide; ++y)
            for (unsigned x = 1; x + 1 < kSide; ++x) p[place(x, y)] = 0xFF000000 | std::uint32_t(std::max(depth(float(x), float(y)), 0.f) * kUnit);
    }
    double soften(float pixel, bool over) {
        auto s = std::make_unique<Soften>();
        const float height[4]{over ? 1000.f : -1000.f, 0, 0, 0};
        s->begin(kDeep, pixel, height);
        const auto from = std::chrono::steady_clock::now();
        while (!s->done()) s->strip(p.data(), false);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
    }
    // The light at a place that lies so deep, blended like the PICA does
    float light(float x, float y, float deep) const {
        const int ix = int(x), iy = int(y);
        const float fx = x - ix, fy = y - iy;
        const auto one = [&](int a, int b) { const auto v = p[place(a, b)]; return deep * kUnit <= float(v & 0xFFFFFF) ? float(v >> 24) / 255 : 0.f; };
        return (one(ix, iy) * (1 - fx) + one(ix + 1, iy) * fx) * (1 - fy) + (one(ix, iy + 1) * (1 - fx) + one(ix + 1, iy + 1) * fx) * fy;
    }
};

int main() {
    for (const float pixel : {3.5f, 5.47f, 7.f, 17.2f}) {
        // A floor, 45 degrees to the sun, that meets a wall: nothing gets dark
        Map plain([&](float x, float y) { return 15000 - (y < 200 ? 4 * (200 - y) : 0) * pixel - y * pixel - .3f * x * pixel; });
        plain.soften(pixel, true);
        for (unsigned y = 1; y + 1 < kSide; ++y)
            for (unsigned x = 1; x + 1 < kSide; ++x) assert(plain.p[place(x, y)] >> 24 == 255);
        for (const float high : {600.f, 300.f, 70.f}) {
            const bool over = high > 500;
            if (high < pixel * 10) continue; // Too low for a wide map
            const float slope = .37f;
            const auto beyond = [&](float x, float y) { return (x - 250 - slope * (y - 250)) / std::sqrt(1 + slope * slope); }; // Pixels to the edge
            const auto floor = [&](float, float y) { return 15000 - y * pixel; };
            Map m([&](float x, float y) { return floor(x, y) - (beyond(x, y) < 0 ? high : 0); });
            const double time = m.soften(pixel, over);
            // Along the edge the light at one distance is the same: no steps. Across it, it only grows.
            float before = 0, start = 0, end = 0, worst = 0;
            for (float away = -45; away <= 45; away += 1) {
                float least = 1, most = 0, sum = 0;
                for (int k = 0; k < 400; ++k) {
                    const float y = 150 + k * .5f, x = 250 + slope * (y - 250) + away / pixel * std::sqrt(1 + slope * slope);
                    const float l = m.light(x, y, floor(x, y) - 2 * pixel - 10);
                    least = std::min(least, l), most = std::max(most, l), sum += l / 400;
                }
                worst = std::max(worst, most - least);
                assert(sum >= before - .02f);
                if (sum < .05f) start = away;
                if (sum < .95f) end = away;
                before = sum;
            }
            std::printf("pixel %.1f, %.0f high: fades from %.0f to %.0f units, steps of %.0f %% along the edge, %.1f ms\n", double(pixel), double(high), double(start), double(end), double(100 * worst), time);
            assert(start < (over ? -5 : 12) && end > (high < 100 ? 4 : 8) && end < (pixel < 10 ? 45 : 55));
            assert(worst < (pixel < 10 ? .15f : .35f));
        }
        // However an edge lies, no part of its fading is flat: that is seen as bands.
        for (const float slope : {0.f, .1f, .37f, 1.f}) {
            const float high = 600, root = std::sqrt(1 + slope * slope);
            const auto floor = [&](float, float y) { return 15000 - y * pixel; };
            Map m([&](float x, float y) { return floor(x, y) - ((x - 250 - slope * (y - 250)) / root < 0 ? high : 0); });
            m.soften(pixel, true);
            float before = 0, flat = 0, longest = 0, steepest = 0;
            for (float away = -40; away <= 40; away += .5f) {
                float sum = 0;
                for (int k = 0; k < 64; ++k) {
                    const float y = 200 + k * .25f, x = 250 + slope * (y - 250) + away / pixel * root;
                    sum += m.light(x, y, floor(x, y) - 2 * pixel - 10) / 64;
                }
                flat = sum > .06f && sum < .94f && sum - before < .003f ? flat + .5f : 0;
                longest = std::max(longest, flat), steepest = std::max(steepest, sum - before);
                before = sum;
            }
            std::printf("pixel %.1f, slant %.2f: flat for %.1f units, at most %.1f %% in half a unit\n", double(pixel), double(slope), double(longest), double(100 * steepest));
            assert(longest < 2);
        }
    }
    // A grating with holes as wide as Earth Temple's, 25 of 37 units, which hangs aslant: high up, and as low as a window.
    for (const float pixel : {3.5f, 5.47f, 7.f})
        for (const bool over : {true, false}) {
            const float turn = .35f, c = std::cos(turn), s = std::sin(turn);
            const auto floor = [&](float, float y) { return 15000 - y * pixel; };
            const auto bar = [&](float x, float y) {
                const float u = (x * c + y * s) * pixel / 37, v = (y * c - x * s) * pixel / 37;
                return u - std::floor(u) < .33f || v - std::floor(v) < .33f;
            };
            Map m([&](float x, float y) { return floor(x, y) - (bar(x, y) && x > 80 && x < 420 && y > 80 && y < 420 ? 300 : 0); });
            // The height over which a rim is lost: far above it, or a little below it, where only bars lose theirs
            auto soft = std::make_unique<Soften>();
            const float height[4]{over ? 1000.f : -100.f, 0, 0, 0};
            soft->begin(kDeep, pixel, height);
            while (!soft->done()) soft->strip(m.p.data(), false);
            float least = 1, most = 0, rough = 0, mean = 0;
            unsigned count = 0;
            for (unsigned y = 150; y < 350; ++y)
                for (unsigned x = 150; x < 350; ++x) {
                    const auto at = [&](int dx, int dy) { return m.light(float(int(x) + dx), float(int(y) + dy), floor(0, float(int(y) + dy)) - 2 * pixel - 10); };
                    const float l = at(0, 0);
                    least = std::min(least, l), most = std::max(most, l), mean += l, ++count;
                    rough = std::max(rough, std::fabs(l - (at(1, 0) + at(-1, 0) + at(0, 1) + at(0, -1)) / 4));
                }
            mean /= float(count);
            std::printf("grating, pixel %.1f, %s: light from %.0f to %.0f %%, %.0f in the middle, a pixel differs by %.0f %% from its neighbours\n", double(pixel), over ? "high" : "low", double(100 * least), double(100 * most), double(100 * mean), double(100 * rough));
            // As low as a table, where two bars meet they are a thing with a rim of its own
            assert(most - least > .3f && std::fabs(mean - .67f * .67f) < (over ? .03f : .25f) && rough < (over ? .2f : .5f));
        }
    std::puts("ok");
}
