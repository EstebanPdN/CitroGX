#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace render::shadow {
// A map of the sun covers a window of the light's plane. What lies in the window reads that map, the rest reads a wider
// one. A large triangle is cut exactly along the edge of the window. Giving it to one map as a whole changed the shadow
// on all of it whenever the window moved, close to the player, too.
struct MapWindow {
    float row[2][4];                 // From a mesh's own coordinates to the light's plane
    float low[2], high[2];
    bool on{};
    float at(unsigned axis, const float* p) const {
        const float* r = row[axis];
        return r[0] * p[0] + r[1] * p[1] + r[2] * p[2] + r[3];
    }
    bool holds(const float* p) const {
        for (unsigned a = 0; a < 2; ++a)
            if (const float v = at(a, p); v < low[a] || v > high[a]) return false;
        return true;
    }
    // 0: apart, 1: across the edge, 2: wholly inside
    unsigned covers(const float* center, const float* extent) const {
        bool all = true;
        for (unsigned a = 0; a < 2; ++a) {
            const float* r = row[a];
            const float c = at(a, center), w = std::fabs(r[0]) * extent[0] + std::fabs(r[1]) * extent[1] + std::fabs(r[2]) * extent[2];
            if (c + w <= low[a] || c - w >= high[a]) return 0;
            all &= c - w >= low[a] && c + w <= high[a];
        }
        return all ? 2 : 1;
    }
    unsigned covers(const float* p, const float* q, const float* o) const {
        bool all = true;
        for (unsigned a = 0; a < 2; ++a) {
            const float x = at(a, p), y = at(a, q), z = at(a, o);
            const float least = std::min(x, std::min(y, z)), most = std::max(x, std::max(y, z));
            if (most <= low[a] || least >= high[a]) return 0;
            all &= least >= low[a] && most <= high[a];
        }
        return all ? 2 : 1;
    }
};

struct Corner {
    float at[3];
    float share[3];                  // Of the triangle's own corners
};

class Splitter {
public:
    static constexpr unsigned kMost = 8, kParts = 48;
    struct Part { Corner corner[kMost]; unsigned count, source; }; // Convex, in the order of the triangle

    // Cuts a triangle by the windows, the finest one first. The part in window n gets number n; what is in none gets `count`.
    // On the triangle's own sides there are no points but those where a window's edge crosses them, which the triangle
    // beside it finds, too: no gaps. False: too many parts.
    bool cut(const MapWindow* window, unsigned count, const float (&p)[3][3], unsigned from = 0) {
        parts_ = 0, open_ = 1;
        for (unsigned i = 0; i < 3; ++i) {
            std::memcpy(left_[0].c[i].at, p[i], sizeof p[i]);
            for (unsigned j = 0; j < 3; ++j) left_[0].c[i].share[j] = i == j;
        }
        for (unsigned n = from; n < count && open_; ++n) {
            if (!window[n].on) continue;
            const unsigned had = open_;
            Triangle now[kParts];
            std::copy(left_, left_ + had, now);
            open_ = 0;
            for (unsigned k = 0; k < had; ++k) {
                const Triangle& t = now[k];
                const unsigned c = window[n].covers(t.c[0].at, t.c[1].at, t.c[2].at);
                if (!(c == 2 ? keep(t, n) : c ? divide(window[n], t, n) : leave(t))) return false;
            }
        }
        for (unsigned k = 0; k < open_; ++k)
            if (!keep(left_[k], count)) return false;
        return true;
    }
    unsigned parts() const { return parts_; }
    const Part& part(unsigned n) const { return part_[n]; }

private:
    struct Triangle { Corner c[3]; };
    struct Point { Corner c; std::uint8_t on; }; // Bit n: it lies on side n of the triangle, from corner n to the next

    bool keep(const Triangle& t, unsigned source) {
        if (parts_ == kParts) return false;
        Part& p = part_[parts_++];
        std::copy(t.c, t.c + 3, p.corner);
        p.count = 3, p.source = source;
        return true;
    }
    bool leave(const Triangle& t) {
        if (open_ == kParts) return false;
        left_[open_++] = t;
        return true;
    }
    // The point of a side on a line. Always reckoned from the same end: both triangles of the side get the same bits.
    static Point between(const MapWindow& w, unsigned axis, float limit, const Point& a, const Point& b) {
        const Point *from = &a, *to = &b;
        for (unsigned i = 0; i < 3; ++i) {
            if (a.c.at[i] == b.c.at[i]) continue;
            if (a.c.at[i] > b.c.at[i]) std::swap(from, to);
            break;
        }
        const float s = w.at(axis, from->c.at), e = w.at(axis, to->c.at);
        const float t = std::clamp((limit - s) / (e - s), 0.f, 1.f);
        Point m;
        for (unsigned i = 0; i < 3; ++i) {
            m.c.at[i] = from->c.at[i] + t * (to->c.at[i] - from->c.at[i]);
            m.c.share[i] = from->c.share[i] + t * (to->c.share[i] - from->c.share[i]);
        }
        m.on = a.on & b.on;
        return m;
    }
    static float turn(const Corner& a, const Corner& b, const Corner& c) { // Twice the area, in shares: 1 is the whole
        return (b.share[1] - a.share[1]) * (c.share[2] - a.share[2]) - (b.share[2] - a.share[2]) * (c.share[1] - a.share[1]);
    }
    static bool same(const Corner& a, const Corner& b) { return a.at[0] == b.at[0] && a.at[1] == b.at[1] && a.at[2] == b.at[2]; }

    bool divide(const MapWindow& w, const Triangle& t, unsigned source) {
        // What lies in the window
        Point in[2][12];
        unsigned count = 3, which = 0;
        for (unsigned i = 0; i < 3; ++i) in[0][i] = {t.c[i], std::uint8_t(1u << i | 1u << (i + 2) % 3)};
        for (unsigned side = 0; side < 4 && count; ++side) {
            const unsigned axis = side / 2;
            const bool upper = side & 1;
            const float limit = upper ? w.high[axis] : w.low[axis];
            const Point* const p = in[which];
            Point* const q = in[which ^ 1];
            float d[12];
            for (unsigned i = 0; i < count; ++i) d[i] = upper ? limit - w.at(axis, p[i].c.at) : w.at(axis, p[i].c.at) - limit;
            unsigned n = 0;
            for (unsigned i = 0; i < count; ++i) {
                const unsigned j = i + 1 == count ? 0 : i + 1;
                if (d[i] >= 0) q[n++] = p[i];
                if ((d[i] > 0 && d[j] < 0) || (d[i] < 0 && d[j] > 0)) q[n++] = between(w, axis, limit, p[i], p[j]);
            }
            count = n, which ^= 1;
        }
        const Point* const inside = in[which];
        if (count < 3) return leave(t);
        if (count > kMost || parts_ == kParts) return false;
        Part& own = part_[parts_++];
        own.count = count, own.source = source;
        for (unsigned i = 0; i < count; ++i) own.corner[i] = inside[i].c;

        // The rest: between the triangle's outline and that part's.
        unsigned first = count;
        for (unsigned i = 0; i < count && first == count; ++i)
            if (inside[i].on) first = i;
        Corner line[24];
        if (first == count) {        // It touches no side: a hole, with a way in from the first corner
            unsigned near = 0;
            float least = 1e30f;
            for (unsigned i = 0; i < count; ++i) {
                const float x = inside[i].c.share[1], y = inside[i].c.share[2];
                if (x * x + y * y < least) least = x * x + y * y, near = i;
            }
            unsigned n = 0;
            for (unsigned i = 0; i < 3; ++i) line[n++] = t.c[i];
            line[n++] = t.c[0];
            for (unsigned i = 0; i <= count; ++i) line[n++] = inside[(near + count - i) % count].c;
            return ears(line, n);
        }
        // Where a point lies on the outline: side + part of the way
        const auto along = [&](const Point& p) {
            for (unsigned i = 0; i < 3; ++i)
                if (same(p.c, t.c[i])) return float(i);
            unsigned side = 0;
            while (!(p.on >> side & 1)) ++side;
            const unsigned next = (side + 1) % 3;
            const float *s = t.c[side].at, *e = t.c[next].at;
            float l = 0, m = 0;
            for (unsigned i = 0; i < 3; ++i) l += (e[i] - s[i]) * (e[i] - s[i]), m += (e[i] - s[i]) * (p.c.at[i] - s[i]);
            return float(side) + std::clamp(m / l, 1e-6f, .999999f);
        };
        for (unsigned i = 0; i < count;) {
            const unsigned s = (first + i) % count;
            unsigned steps = 1;
            const auto at = [&](unsigned k) -> const Point& { return inside[(s + k) % count]; };
            if (at(0).on & at(1).on) { ++i; continue; } // Along the outline: nothing is beside it
            while (!at(steps).on) ++steps;
            // From s round the outline to the end of this chain, and back along the chain
            const float start = along(at(0));
            float end = along(at(steps));
            if (end <= start) end += 3;
            unsigned n = 0;
            line[n++] = at(0).c;
            for (unsigned k = unsigned(start) + 1; float(k) < end; ++k) line[n++] = t.c[k % 3];
            for (unsigned k = steps; k > 0; --k) line[n++] = at(k).c;
            if (n >= 3 && !ears(line, n)) return false;
            i += steps;
        }
        return true;
    }
    // Cuts a polygon into triangles that have no other corners than its own.
    bool ears(Corner* p, unsigned n) {
        // Three points of one side are never quite in line: such a tip is no ear, or its point would hang in the air.
        constexpr float kFlat = 2e-7f;
        while (n > 3) {
            unsigned best = n;
            float wide = 0;
            for (unsigned i = 0; i < n; ++i) {
                const Corner &a = p[i ? i - 1 : n - 1], &b = p[i], &c = p[i + 1 == n ? 0 : i + 1];
                const float area = turn(a, b, c);
                if (area <= kFlat) continue;
                // The least pointed one: long thin triangles have the worst depth
                const float x = c.share[1] - a.share[1], y = c.share[2] - a.share[2], good = area / (x * x + y * y + 1e-12f);
                if (best < n && good <= wide) continue;
                bool free = true;
                for (unsigned k = 0; k < n && free; ++k) {
                    if (same(p[k], a) || same(p[k], b) || same(p[k], c)) continue;
                    free = !(turn(a, b, p[k]) >= -kFlat && turn(b, c, p[k]) >= -kFlat && turn(c, a, p[k]) >= -kFlat);
                }
                if (free) best = i, wide = good;
            }
            if (best == n) {         // Nothing but what the last bits left
                double all = 0;
                for (unsigned i = 2; i < n; ++i) all += turn(p[0], p[i - 1], p[i]);
                return std::fabs(all) < 1e-4;
            }
            if (!leave({{p[best ? best - 1 : n - 1], p[best], p[best + 1 == n ? 0 : best + 1]}})) return false;
            for (unsigned k = best; k + 1 < n; ++k) p[k] = p[k + 1];
            --n;
        }
        return turn(p[0], p[1], p[2]) <= 0 || leave({{p[0], p[1], p[2]}});
    }

    Triangle left_[kParts];
    Part part_[kParts];
    unsigned open_{}, parts_{};
};

// How far each triangle of a cluster reaches in the light's plane, in 255 parts of the cluster's own reach. The windows move
// with the player in every step, but these stay as long as the sun does: they settle all but the triangles close to a line.
struct Reach {
    float axis[2][3]{}, wide[2]{};   // The plane's directions in the mesh's coordinates; half the cluster along them
    struct Box { std::uint8_t low[2], high[2]; };
    void aim(const float (&to)[2][3], const float* extent) {
        for (unsigned a = 0; a < 2; ++a) {
            wide[a] = 1e-6f;
            for (unsigned i = 0; i < 3; ++i) axis[a][i] = to[a][i], wide[a] += std::fabs(to[a][i]) * extent[i];
        }
    }
    Box of(const float (&p)[3][3], const float* center) const {
        Box b;
        for (unsigned a = 0; a < 2; ++a) {
            const float* const r = axis[a];
            float low = 1e30f, high = -1e30f;
            for (const auto& q : p) {
                const float v = r[0] * (q[0] - center[0]) + r[1] * (q[1] - center[1]) + r[2] * (q[2] - center[2]);
                low = std::min(low, v), high = std::max(high, v);
            }
            const float to = 127.5f / wide[a];
            b.low[a] = std::uint8_t(std::clamp(int((low + wide[a]) * to), 0, 255));
            b.high[a] = std::uint8_t(std::clamp(int((high + wide[a]) * to) + 1, 0, 255));
        }
        return b;
    }
};

// The lines of the windows' edges that run through one cluster: mostly one, seldom more than two. A corner gets one bit for
// each line that it lies beyond, and by the bits of its three corners a triangle is mostly settled.
class Lines {
public:
    static constexpr unsigned kMost = 16; // Four edges of each of four windows
    static constexpr unsigned kAcross = 0x80; // `of`: it lies across the edge of this window
    void set(const MapWindow* window, unsigned from, unsigned count, const float* center, const float* extent) {
        windows_ = lines_ = 0, rest_ = count, bits_[0] = 0;
        for (unsigned n = from; n < count; ++n) {
            unsigned bits = 0;
            bool apart = false;
            for (unsigned a = 0; a < 2; ++a) {
                const float* r = window[n].row[a];
                const float c = window[n].at(a, center), w = std::fabs(r[0]) * extent[0] + std::fabs(r[1]) * extent[1] + std::fabs(r[2]) * extent[2];
                apart |= c + w <= window[n].low[a] || c - w >= window[n].high[a];
                if (c - w < window[n].low[a]) bits |= 1u << lines_, line_[lines_++] = {&window[n], window[n].low[a], std::uint8_t(a), false, -1, 256};
                if (c + w > window[n].high[a]) bits |= 1u << lines_, line_[lines_++] = {&window[n], window[n].high[a], std::uint8_t(a), true, -1, 256};
            }
            if (apart) { while (bits) bits &= bits - 1, --lines_; continue; }
            if (!bits) { rest_ = n; break; } // This one holds all of the cluster
            bits_[windows_] = bits, number_[windows_++] = n;
        }
    }
    // Where the lines lie in the numbers of a Reach. A map may be older than it, and turned a little: `least` and `most`
    // leave room for that.
    void measure(const Reach& reach, const float* center, const float* extent) {
        for (unsigned l = 0; l < lines_; ++l) {
            Line& line = line_[l];
            const float* const r = line.window->row[line.axis];
            const float* const u = reach.axis[line.axis];
            const float s = (r[0] * u[0] + r[1] * u[1] + r[2] * u[2]) / (u[0] * u[0] + u[1] * u[1] + u[2] * u[2]);
            float off = 0;
            for (unsigned i = 0; i < 3; ++i) off += std::fabs(r[i] - s * u[i]) * extent[i];
            line.least = -1, line.most = 256; // Nothing is certain
            if (!(s > 0)) continue;
            const float to = 127.5f / reach.wide[line.axis], at = ((line.limit - line.window->at(line.axis, center)) / s + reach.wide[line.axis]) * to, room = off / s * to + .1f;
            line.least = std::int16_t(std::clamp(int(at - room + 1) - 1, -1, 255)), line.most = std::int16_t(std::clamp(int(at + room) + 1, 0, 256));
        }
    }
    // As the other `of`; kUnsure: only the corners tell.
    static constexpr unsigned kUnsure = 0xff;
    unsigned of(const Reach::Box& b) const {
        unsigned any = 0, all = 0;
        for (unsigned l = 0; l < lines_; ++l) {
            const Line& line = line_[l];
            const int low = b.low[line.axis], high = b.high[line.axis];
            if (high <= line.least) { if (!line.upper) any |= 1u << l, all |= 1u << l; }
            else if (low >= line.most) { if (line.upper) any |= 1u << l, all |= 1u << l; }
            else return kUnsure;
        }
        return of(any, all);
    }
    unsigned bits(const float* p) const {
        unsigned b = 0;
        for (unsigned l = 0; l < lines_; ++l) {
            const float v = line_[l].window->at(line_[l].axis, p);
            if (line_[l].upper ? v > line_[l].limit : v < line_[l].limit) b |= 1u << l;
        }
        return b;
    }
    // The first window that holds a triangle wholly, or kAcross + the first that holds a part of it. `any`: the bits that at
    // least one of its corners has; `all`: those of all three.
    unsigned of(unsigned any, unsigned all) const {
        if (!(any & bits_[0])) return windows_ ? number_[0] : rest_;
        if (!(all & bits_[0])) return kAcross + number_[0];
        return beyond(1, any, all);
    }
    // The same for what lies beyond window n.
    unsigned after(unsigned n, unsigned any, unsigned all) const {
        unsigned k = 0;
        while (k < windows_ && number_[k] <= n) ++k;
        return beyond(k, any, all);
    }
    // The only line of window n that a triangle lies across; kMost: more than one.
    unsigned only(unsigned n, unsigned any) const {
        for (unsigned k = 0; k < windows_; ++k)
            if (number_[k] == n) any &= bits_[k];
        if (any & (any - 1)) return kMost;
        unsigned l = 0;
        while (!(any >> l & 1)) ++l;
        return l;
    }
    // Where the side from p to q crosses line l, as a part of the way from p. Reckoned like Splitter::between(), so that a
    // triangle that needed that one has the very same point.
    float cross(unsigned l, const float* p, const float* q, float (&at)[3]) const {
        const float *from = p, *to = q;
        for (unsigned i = 0; i < 3; ++i) {
            if (p[i] == q[i]) continue;
            if (p[i] > q[i]) std::swap(from, to);
            break;
        }
        const float s = line_[l].window->at(line_[l].axis, from), e = line_[l].window->at(line_[l].axis, to);
        const float t = std::clamp((line_[l].limit - s) / (e - s), 0.f, 1.f);
        for (unsigned i = 0; i < 3; ++i) at[i] = from[i] + t * (to[i] - from[i]);
        return from == p ? t : 1 - t;
    }
private:
    unsigned beyond(unsigned k, unsigned any, unsigned all) const {
        for (; k < windows_; ++k) {
            if (all & bits_[k]) continue;
            return any & bits_[k] ? kAcross + number_[k] : number_[k];
        }
        return rest_;
    }
    struct Line { const MapWindow* window; float limit; std::uint8_t axis; bool upper; std::int16_t least, most; } line_[kMost];
    unsigned bits_[4]{}, number_[4]{}, windows_{}, lines_{}, rest_{};
};
} // namespace render::shadow
