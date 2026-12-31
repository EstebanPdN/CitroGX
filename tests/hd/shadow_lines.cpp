// The quick way to settle which window a triangle reads (Reach, Lines) says the same as looking at each window, and where it
// cuts a side, the point is the very one that Splitter finds: neighbours cut by either way leave no gap.
#include "shadow_split.hpp"
#include <array>
#include <cstdio>
#include <random>
#include <set>
using namespace render::shadow;
int main() {
    std::mt19937 rnd(11);
    std::uniform_real_distribution<float> any(-1, 1);
    unsigned long long sure = 0, unsure = 0, wrong = 0, crossed = 0, single = 0, points = 0, other = 0;
    for (unsigned round = 0; round < 20000; ++round) {
        MapWindow w[4]{};
        const float turned = round % 4 ? .002f : .05f; // The maps' directions differ by this
        float row[2][3];
        for (float& c : row[0]) c = any(rnd);
        for (float& c : row[1]) c = any(rnd);
        const float dot = (row[0][0] * row[1][0] + row[0][1] * row[1][1] + row[0][2] * row[1][2]) / (row[0][0] * row[0][0] + row[0][1] * row[0][1] + row[0][2] * row[0][2]);
        for (unsigned c = 0; c < 3; ++c) row[1][c] -= dot * row[0][c];
        float reach = 660;
        for (auto& v : w) {
            for (unsigned a = 0; a < 2; ++a) {
                for (unsigned c = 0; c < 3; ++c) v.row[a][c] = (row[a][c] + turned * any(rnd)) / (2 * reach);
                v.row[a][3] = .2f * any(rnd);
                v.low[a] = -.4f + .1f * any(rnd), v.high[a] = .4f + .1f * any(rnd);
            }
            v.on = true, reach *= 2.5f;
        }
        float plane[2][3], center[3], extent[3];
        for (unsigned a = 0; a < 2; ++a) for (unsigned c = 0; c < 3; ++c) plane[a][c] = row[a][c];
        for (unsigned c = 0; c < 3; ++c) center[c] = 2500 * any(rnd), extent[c] = 20 + 400 * (any(rnd) + 1);
        Reach r;
        r.aim(plane, extent);
        Lines lines;
        lines.set(w, 0, 3, center, extent);
        lines.measure(r, center, extent);
        const auto slow = [&](const float (&p)[3][3], unsigned from) {
            for (unsigned n = from; n < 3; ++n)
                if (const unsigned c = w[n].covers(p[0], p[1], p[2])) return c == 2 ? n : n + Lines::kAcross;
            return 3u;
        };
        for (unsigned k = 0; k < 40; ++k) {
            float p[3][3];
            const float size = k % 4 ? .15f : 1;
            float middle[3];
            for (float& c : middle) c = any(rnd) * (1 - size);
            for (auto& v : p) for (unsigned c = 0; c < 3; ++c) v[c] = center[c] + extent[c] * std::clamp(middle[c] + size * any(rnd), -1.f, 1.f);
            const unsigned should = slow(p, 0), quick = lines.of(r.of(p, center));
            unsigned bits[3];
            for (unsigned i = 0; i < 3; ++i) bits[i] = lines.bits(p[i]);
            const unsigned one = bits[0] | bits[1] | bits[2], all = bits[0] & bits[1] & bits[2];
            if (quick != Lines::kUnsure) ++sure, wrong += quick != should; else ++unsure;
            wrong += lines.of(one, all) != should;
            if (should < Lines::kAcross) continue;
            ++crossed;
            const unsigned n = should - Lines::kAcross, line = lines.only(n, one), rest = lines.after(n, one, all);
            wrong += rest != slow(p, n + 1);
            if (line == Lines::kMost || rest >= Lines::kAcross) continue;
            ++single;
            Splitter s;
            if (!s.cut(w, 3, p, n)) continue;
            std::set<std::array<float, 3>> found;
            for (unsigned i = 0; i < s.parts(); ++i) for (unsigned c = 0; c < s.part(i).count; ++c) found.insert({s.part(i).corner[c].at[0], s.part(i).corner[c].at[1], s.part(i).corner[c].at[2]});
            for (unsigned i = 0; i < 3; ++i) {
                const unsigned j = (i + 1) % 3;
                if (!((bits[i] ^ bits[j]) >> line & 1)) continue;
                float at[3], back[3];
                const float t = lines.cross(line, p[i], p[j], at), u = lines.cross(line, p[j], p[i], back);
                ++points;
                other += !found.count({at[0], at[1], at[2]});
                wrong += std::memcmp(at, back, sizeof at) != 0 || std::fabs(t + u - 1) > 1e-5f;
            }
        }
    }
    std::printf("%llu settled at once, %llu by their corners, %llu across an edge, %llu of them across one line, %llu points\n", sure, unsure, crossed, single, points);
    std::printf("%llu wrong, %llu points that the other way does not have\n", wrong, other);
    return wrong || other || sure < unsure ? 1 : 0;
}
