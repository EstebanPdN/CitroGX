// Neighbouring shapes with separate origins: count the pixels that lie in neither of them, as the PICA200 rounds,
// before and after seams::close().
#include "citrogx/native_format.h"
#include "citrogx/seams.hpp"

#include <cassert>
#include <cstdio>
#include <random>
#include <span>
#include <vector>

using namespace citrogx;

namespace {

constexpr int kWide = 400, kHigh = 240;
constexpr unsigned kStride = 20;

struct Patch {
    std::vector<std::uint8_t> file;
    native::Shape shape{};

    float* vertex(unsigned v) { return reinterpret_cast<float*>(file.data() + shape.vertices + v * kStride); }
    std::uint16_t* index() { return reinterpret_cast<std::uint16_t*>(file.data() + shape.indices); }
};

Patch patch(std::span<const seams::Vector> corners, std::span<const std::uint16_t> index) {
    Patch out;
    native::Shape& s = out.shape;
    s.stride = kStride;
    s.vertexCount = unsigned(corners.size()), s.indexCount = unsigned(index.size());
    s.groupCount = 1;
    s.vertices = 0, s.indices = s.vertexCount * kStride;
    out.file.resize(s.indices + index.size_bytes(), 0xA5);
    float low[3]{1e9f, 1e9f, 1e9f}, high[3]{-1e9f, -1e9f, -1e9f};
    for (const auto& c : corners) {
        const float p[3]{c.x, c.y, c.z};
        for (unsigned k = 0; k < 3; ++k) {
            low[k] = std::min(low[k], p[k]), high[k] = std::max(high[k], p[k]);
        }
    }
    for (unsigned k = 0; k < 3; ++k) {
        s.origin[k] = (low[k] + high[k]) / 2, s.extent[k] = (high[k] - low[k]) / 2;
    }
    for (unsigned v = 0; v < corners.size(); ++v) {
        const float p[3]{corners[v].x - s.origin[0], corners[v].y - s.origin[1], corners[v].z - s.origin[2]};
        std::memcpy(out.vertex(v), p, sizeof p);
    }
    std::memcpy(out.index(), index.data(), index.size_bytes());
    return out;
}

bool close(Patch& p) {
    std::vector<std::uint32_t> room((seams::roomFor(p.shape) + 3) / 4);
    return seams::close(p.file.data(), p.shape, room.data());
}

// The vertex program calculates with 16 bits after the first one.
float pica(double v) {
    if (v == 0) {
        return 0;
    }
    int e;
    const double m = std::frexp(v, &e);
    return float(std::ldexp(std::trunc(std::ldexp(m, 17)), e - 17));
}

struct Point {
    int x, y;
    bool front;
};
using Picture = std::vector<std::uint8_t>;

void draw(Picture& to, Point a, Point b, Point c) {
    long area = long(b.x - a.x) * (c.y - a.y) - long(b.y - a.y) * (c.x - a.x);
    if (!area || !a.front || !b.front || !c.front) {
        return;
    }
    if (area < 0) {
        std::swap(b, c);
    }
    const auto edge = [](Point p, Point q, int x, int y) {
        const long v = long(q.x - p.x) * (y - p.y) - long(q.y - p.y) * (x - p.x);
        return q.y < p.y || (q.y == p.y && q.x > p.x) ? v : v - 1; // One of two triangles gets the edge.
    };
    const int x0 = std::max(0, std::min({a.x, b.x, c.x}) >> 4), x1 = std::min(kWide - 1, std::max({a.x, b.x, c.x}) >> 4);
    const int y0 = std::max(0, std::min({a.y, b.y, c.y}) >> 4), y1 = std::min(kHigh - 1, std::max({a.y, b.y, c.y}) >> 4);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const int px = x * 16 + 8, py = y * 16 + 8;
            if (edge(b, c, px, py) >= 0 && edge(c, a, px, py) >= 0 && edge(a, b, px, py) >= 0) {
                to[y * kWide + x] = 1;
            }
        }
    }
}

struct View {
    double m[3][4];
};
Picture picture(std::vector<Patch>& patches, const View& view) {
    Picture out(kWide * kHigh);
    const double sy = 1.732, sx = sy * .6;
    for (Patch& patch : patches) {
        const native::Shape& s = patch.shape;
        float rows[3][4];
        for (int r = 0; r < 3; ++r) {
            double last = view.m[r][3];
            for (int c = 0; c < 3; ++c) {
                rows[r][c] = pica(view.m[r][c]), last += view.m[r][c] * s.origin[c];
            }
            rows[r][3] = pica(float(last));
        }
        std::vector<Point> points;
        for (unsigned v = 0; v < s.vertexCount; ++v) {
            double e[3];
            for (int r = 0; r < 3; ++r) {
                float sum = 0;
                for (int c = 0; c < 3; ++c) {
                    sum = pica(double(sum) + pica(double(rows[r][c]) * pica(patch.vertex(v)[c])));
                }
                e[r] = pica(double(sum) + rows[r][3]);
            }
            const double w = -e[2], x = pica(e[0] * pica(sx)), y = pica(e[1] * pica(sy));
            const double px = (x / w + 1) * kWide / 2, py = (1 - y / w) * kHigh / 2;
            const bool front = w > 5 && std::fabs(px) < 1e5 && std::fabs(py) < 1e5;
            points.push_back({front ? int(std::floor(px * 16 + .5)) : 0, front ? int(std::floor(py * 16 + .5)) : 0, front});
        }
        for (unsigned i = 0; i < s.indexCount; i += 3) {
            draw(out, points[patch.index()[i]], points[patch.index()[i + 1]], points[patch.index()[i + 2]]);
        }
    }
    return out;
}

// Empty pixels between two covered ones.
unsigned holes(const Picture& p) {
    unsigned n = 0;
    for (int y = 1; y < kHigh - 1; ++y) {
        for (int x = 1; x < kWide - 1; ++x) {
            const int i = y * kWide + x;
            n += !p[i] && ((p[i - 1] && p[i + 1]) || (p[i - kWide] && p[i + kWide]));
        }
    }
    return n;
}

constexpr std::uint16_t kQuad[]{0, 1, 2, 0, 2, 3};

} // namespace

int main() {
    // A wall of 12 x 8 patches far from the zero of the model. Each patch has its own origin.
    std::mt19937 random(11);
    const auto any = [&](double from, double to) { return std::uniform_real_distribution<double>(from, to)(random); };
    std::vector<float> across, up;
    for (unsigned i = 0; i <= 12; ++i) {
        across.push_back(float(21000. + i * 150 + any(-40, 40)));
    }
    for (unsigned i = 0; i <= 8; ++i) {
        up.push_back(float(-7000. + i * 150 + any(-40, 40)));
    }
    std::vector<Patch> open, closed;
    for (unsigned y = 0; y < 8; ++y) {
        for (unsigned x = 0; x < 12; ++x) {
            const seams::Vector corner[]{{across[x], up[y], -9000.f}, {across[x + 1], up[y], -9000.f},
                                         {across[x + 1], up[y + 1], -9000.f}, {across[x], up[y + 1], -9000.f}};
            open.push_back(patch(corner, kQuad));
            closed.push_back(open.back());
            assert(close(closed.back()));
        }
    }
    unsigned before = 0, after = 0;
    for (unsigned n = 0; n < 150; ++n) {
        const double turn = any(-.5, .5), lean = any(-.3, .3), eye[3]{any(21500, 22300), any(-6700, -6100), any(-8500, -7900)};
        const double st = std::sin(turn), ct = std::cos(turn), sl = std::sin(lean), cl = std::cos(lean);
        const double rows[3][3]{{ct, 0, -st}, {-st * sl, cl, -ct * sl}, {st * cl, sl, ct * cl}};
        View v{};
        for (int r = 0; r < 3; ++r) {
            for (int c = 0; c < 3; ++c) {
                v.m[r][c] = float(rows[r][c]);
            }
            v.m[r][3] = float(-(rows[r][0] * eye[0] + rows[r][1] * eye[1] + rows[r][2] * eye[2]));
        }
        before += holes(picture(open, v)), after += holes(picture(closed, v));
    }
    std::printf("%u pixels in neither shape before, %u after\n", before, after);
    // The distance is smaller than a sixteenth of a pixel for small patches far away, so a few pixels stay.
    assert(before > 100 && after * 10 < before);

    // The four corners go straight out by the reach, in their plane. No other byte changes.
    const seams::Vector square[]{{0, 0, 0}, {600, 0, 0}, {600, 600, 0}, {0, 600, 0}};
    Patch one = patch(square, kQuad), was = one;
    assert(close(one));
    const float far = seams::reach(one.shape);
    assert(far == .1f);
    for (unsigned v = 0; v < 4; ++v) {
        for (unsigned k = 0; k < 2; ++k) {
            assert(std::fabs(std::fabs(one.vertex(v)[k]) - (300 + far)) < 1e-3f);
        }
        assert(one.vertex(v)[2] == 0);
        assert(!std::memcmp(one.vertex(v) + 3, was.vertex(v) + 3, kStride - 12));
    }
    native::Cluster cluster[]{{0, 6, {}, {300, 300, 0}}};
    one.shape.clusterCount = 1;
    seams::grow(one.shape, cluster);
    for (unsigned v = 0; v < 4; ++v) {
        for (unsigned k = 0; k < 2; ++k) {
            assert(std::fabs(one.vertex(v)[k]) <= cluster[0].extent[k] && std::fabs(one.vertex(v)[k]) <= one.shape.extent[k]);
        }
    }

    // A closed box has no open edge. Duplicated corners, and -0 in the place of 0, do not make one.
    std::vector<seams::Vector> corner;
    std::vector<std::uint16_t> index;
    for (unsigned axis = 0; axis < 3; ++axis) {
        for (unsigned side = 0; side < 2; ++side) {
            const auto base = std::uint16_t(corner.size());
            for (unsigned n = 0; n < 4; ++n) {
                const float a = side ? 80.f : 0.f, b = n == 1 || n == 2 ? 80.f : 0.f, c = n >= 2 ? 80.f : 0.f;
                corner.push_back(axis == 0 ? seams::Vector{a, b, c} : axis == 1 ? seams::Vector{c, a, b} : seams::Vector{b, c, a});
            }
            for (const unsigned n : kQuad) {
                index.push_back(std::uint16_t(base + n));
            }
        }
    }
    Patch box = patch(corner, index);
    box.shape.origin[0] = box.shape.origin[1] = box.shape.origin[2] = 0;
    for (unsigned v = 0; v < corner.size(); ++v) {
        const float p[3]{v % 2 && !corner[v].x ? -0.f : corner[v].x, corner[v].y, v % 3 && !corner[v].z ? -0.f : corner[v].z};
        std::memcpy(box.vertex(v), p, sizeof p);
    }
    const auto same = box.file;
    assert(close(box) && box.file == same);

    // Two walls that meet in a fold. The ends of the fold can only move along it.
    const seams::Vector walls[]{{0, 0, 0}, {300, 0, 0}, {300, 300, 0}, {0, 300, 0}, {0, 0, 300}, {0, 300, 300}};
    const std::uint16_t two[]{0, 1, 2, 0, 2, 3, 0, 3, 5, 0, 5, 4};
    Patch fold = patch(walls, two), flat = fold;
    assert(close(fold));
    for (const unsigned v : {0u, 3u}) {
        assert(std::fabs(fold.vertex(v)[0] - flat.vertex(v)[0]) < 1e-3f && std::fabs(fold.vertex(v)[2] - flat.vertex(v)[2]) < 1e-3f);
        assert(std::fabs(fold.vertex(v)[1]) > std::fabs(flat.vertex(v)[1]));
    }

    // Refuse what the function cannot do, and leave the bytes alone.
    const std::uint16_t wrong[]{0, 1, 2, 0, 2, 4};
    Patch bad = patch(square, wrong), unchanged = bad;
    assert(!close(bad) && bad.file == unchanged.file);
    for (unsigned n = 0; n < 4; ++n) {
        Patch p = was;
        if (n == 0) p.shape.flags = native::ShapeSkin;
        if (n == 1) p.shape.groupCount = 2;
        if (n == 2) p.shape.matrixKind = 1;
        if (n == 3) p.shape.indexCount = 5;
        assert(!seams::concerns(p.shape) && !seams::close(p.file.data(), p.shape, nullptr) && p.file == was.file);
    }
    std::puts("Seam checks passed.");
}
