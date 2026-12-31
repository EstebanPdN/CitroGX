#pragma once
// What the scenery hides. A small picture of how near the walls, the ground and the cliffs are, made by the CPU for the
// eye of a step before anything is drawn: what lies behind them on all the cells it covers need not be drawn, nor its
// draw method run. It is made for the very eye of the step, so that nothing comes late when the eye turns.
//
// Every doubt is for drawing: a cell counts only where the middle of it is covered, and a thing is hidden only when the
// cells around it are covered, too, and all of them clearly nearer than its nearest point.
#include "matrix.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iterator>

namespace render {
class Veil {
public:
    // A cell is four pixels wide and high. Two cells on each side lie beyond the picture: what stands at its edge is
    // judged by what is next to it, too.
    static constexpr int kEdge = 2, kWide = 100 + 2 * kEdge, kHigh = 60 + 2 * kEdge, kBlock = 4, kAcross = kWide / kBlock, kDown = kHigh / kBlock;

    void look(const Matrix& view, const float (&p)[4][4]) {
        aim(view, p);
        std::memset(cell_, 0, sizeof cell_);
        std::memset(block_, 0, sizeof block_);
        triangles_ = drawn_ = 0;
    }
    // Only where the eye is: enough for beside(), and hides() says no.
    void aim(const Matrix& view, const float (&p)[4][4]) {
        view_ = view;
        scaleX_ = p[0][0] * (kWide / 2 - kEdge), middleX_ = kWide / 2 - p[0][2] * (kWide / 2 - kEdge);
        scaleY_ = -p[1][1] * (kHigh / 2 - kEdge), middleY_ = kHigh / 2 + p[1][2] * (kHigh / 2 - kEdge);
        // Only an eye that sees in perspective, upright
        good_ = p[3][2] == -1 && p[3][3] == 0 && p[0][0] > 0 && p[1][1] > 0 && p[0][1] == 0 && p[1][0] == 0;
        near_ = good_ ? std::max(p[2][3] / (p[2][2] - 1), 1.f) : 1.f; // OpenGL's or the GameCube's: both not nearer than this
        if (!(near_ > 0 && near_ < 1000)) near_ = 1;
        near_ *= 1.02f;
        done_ = false;
        aimed_ = good_;
    }
    // The black bars above and below hide everything; share: of the picture's height, each.
    void bars(float share) {
        const int rows = kEdge + int(share * float(kHigh - 2 * kEdge)) - 1; // One less: they may still be moving
        if (rows <= kEdge) return;
        for (int y = 0; y < rows; ++y)
            for (int x = 0; x < kWide; ++x) cell_[y][x] = cell_[kHigh - 1 - y][x] = 0x7FFFFFFF;
    }
    void half() { done_ = true; }    // To ask while it is being made: the blocks know nothing yet, the cells do
    bool good() const { return good_; }
    bool ready() const { return done_; }
    void forget() { done_ = aimed_ = false; }
    bool aimed() const { return aimed_; }
    const Matrix& view() const { return view_; }

    // Triangles of the scenery. front: from their own places to in front of the eye. back: only their front faces count.
    void cover(const Matrix& front, const std::uint8_t* vertices, unsigned stride, const std::uint16_t* index, unsigned count, bool back) {
        std::fill(std::begin(tag_), std::end(tag_), -1);
        for (unsigned i = 0; i + 2 < count; i += 3) {
            one(front, vertices, stride, index + i, back);
        }
    }
    // The same in an order of its own, the largest first: rank[i] is a triangle's number, size[i] its area as sizeOf()
    // tells it. It ends with the first one below `least`.
    void cover(const Matrix& front, const std::uint8_t* vertices, unsigned stride, const std::uint16_t* index, unsigned count, bool back,
               const std::uint16_t* rank, const std::uint8_t* size, unsigned least) {
        std::fill(std::begin(tag_), std::end(tag_), -1);
        for (unsigned i = 0; i < count && size[i] >= least; ++i) {
            one(front, vertices, stride, index + 3 * rank[i], back);
        }
    }
    // Eight steps for each doubling
    static std::uint8_t sizeOf(float area) { return std::uint8_t(std::clamp(8 * std::log2(std::max(area, 1.f)), 0.f, 255.f)); }
    void finish() {
        for (int y = 0; y < kDown; ++y)
            for (int x = 0; x < kAcross; ++x) {
                std::int32_t least = 0x7FFFFFFF;
                for (int r = 0; r < kBlock; ++r) {
                    const std::int32_t* c = cell_[y * kBlock + r] + x * kBlock;
                    least = std::min(least, std::min(std::min(c[0], c[1]), std::min(c[2], c[3])));
                }
                block_[y][x] = least;
            }
        done_ = good_;
    }

    // A box in front of this eye: its middle and half of its size along the eye's own axes. margin: cells around it.
    bool hides(const float* at, const float* half, int margin) const {
        const float nearest = -at[2] - half[2];
        if (!done_ || !(nearest > near_)) return false;
        const float close = 1 / nearest, away = 1 / (-at[2] + half[2]);
        const auto low = [&](float v) { return v * (v < 0 ? close : away); };
        const auto high = [&](float v) { return v * (v > 0 ? close : away); };
        const float left = middleX_ + scaleX_ * low(at[0] - half[0]), right = middleX_ + scaleX_ * high(at[0] + half[0]);
        const float top = middleY_ + scaleY_ * high(at[1] + half[1]), bottom = middleY_ + scaleY_ * low(at[1] - half[1]);
        if (!(right >= 0 && left < kWide && bottom >= 0 && top < kHigh)) return false; // Beside the picture: others look after it
        const int x0 = std::max(int(std::max(left, 0.f)) - margin, 0), x1 = std::min(int(std::min(right, float(kWide))) + margin, kWide - 1);
        const int y0 = std::max(int(std::max(top, 0.f)) - margin, 0), y1 = std::min(int(std::min(bottom, float(kHigh))) + margin, kHigh - 1);
        const std::int32_t own = std::int32_t(kOne * close * 1.004f) + 2;
        for (int by = y0 / kBlock; by <= y1 / kBlock; ++by)
            for (int bx = x0 / kBlock; bx <= x1 / kBlock; ++bx) {
                if (block_[by][bx] > own) continue;
                const int cy1 = std::min(y1, by * kBlock + kBlock - 1), cx1 = std::min(x1, bx * kBlock + kBlock - 1);
                for (int y = std::max(y0, by * kBlock); y <= cy1; ++y)
                    for (int x = std::max(x0, bx * kBlock); x <= cx1; ++x)
                        if (cell_[y][x] <= own) return false;
            }
        return true;
    }
    // Whether a box lies behind the eye or all to one side of the picture and of the cells around it. As for hides().
    bool beside(const float* at, const float* half) const {
        if (!aimed_) return false;
        if (!(-at[2] + half[2] > 0)) return true;
        // Each side of the picture is a plane through the eye: v = middle + scale * x / depth, on both sides times the depth
        const auto over = [&](float place, float size, float scale, float middle, float most) {
            const float reach = std::fabs(scale) * size;
            return scale * place + reach - middle * at[2] + middle * half[2] < 0 ||                       // Below 0
                   scale * place - reach + (most - middle) * at[2] - (most - middle) * half[2] > 0;      // Beyond the last
        };
        return over(at[0], half[0], scaleX_, middleX_, float(kWide)) || over(at[1], half[1], scaleY_, middleY_, float(kHigh));
    }
    // Not to be seen by this eye: hidden or beside the picture.
    bool misses(const Matrix& front, const float* middle, const float* extent, int margin) const {
        float at[3], half[3];
        apply(front, middle, at);
        for (unsigned r = 0; r < 3; ++r)
            half[r] = std::fabs(front.m[r][0]) * extent[0] + std::fabs(front.m[r][1]) * extent[1] + std::fabs(front.m[r][2]) * extent[2];
        return beside(at, half) || hides(at, half, margin);
    }
    // The same for a box anywhere. front: from where its middle and half sizes are told to in front of this eye.
    bool hides(const Matrix& front, const float* middle, const float* extent, int margin) const {
        float at[3], half[3];
        apply(front, middle, at);
        for (unsigned r = 0; r < 3; ++r)
            half[r] = std::fabs(front.m[r][0]) * extent[0] + std::fabs(front.m[r][1]) * extent[1] + std::fabs(front.m[r][2]) * extent[2];
        return hides(at, half, margin);
    }
    // A ball in the world
    bool hides(const float* place, float radius, int margin) const {
        if (!done_) return false;
        float at[3];
        const float half[3]{radius, radius, radius};
        apply(view_, place, at);
        return hides(at, half, margin);
    }
    unsigned triangles() const { return triangles_; }
    unsigned drawn() const { return drawn_; }
    std::int32_t cell(int x, int y) const { return cell_[y][x]; }
    static constexpr float kOne = float(1 << 28); // A cell holds this through the distance: the nearer, the more

private:
    struct Corner { float x, y, d, sx, sy, w; }; // In front of the eye; on the cells
    void place(Corner& c) const {
        const float w = 1 / c.d;
        c.sx = middleX_ + scaleX_ * c.x * w, c.sy = middleY_ + scaleY_ * c.y * w, c.w = kOne * w;
    }
    const Corner& corner(const Matrix& m, const std::uint8_t* vertices, unsigned stride, unsigned n) {
        Corner& c = kept_[n % kKept];
        if (tag_[n % kKept] == int(n)) return c;
        tag_[n % kKept] = int(n);
        const float* v = reinterpret_cast<const float*>(vertices + n * stride);
        c.x = m.m[0][0] * v[0] + m.m[0][1] * v[1] + m.m[0][2] * v[2] + m.m[0][3];
        c.y = m.m[1][0] * v[0] + m.m[1][1] * v[1] + m.m[1][2] * v[2] + m.m[1][3];
        c.d = -(m.m[2][0] * v[0] + m.m[2][1] * v[1] + m.m[2][2] * v[2] + m.m[2][3]);
        if (c.d >= near_) place(c);
        return c;
    }
    void one(const Matrix& front, const std::uint8_t* vertices, unsigned stride, const std::uint16_t* t, bool back) {
        ++triangles_;
        const unsigned p = t[0] % kKept, q = t[1] % kKept, r = t[2] % kKept;
        if (p != q && q != r && p != r) { // None takes another's place in the store
            const Corner &a = corner(front, vertices, stride, t[0]), &b = corner(front, vertices, stride, t[1]), &c = corner(front, vertices, stride, t[2]);
            shape(a, b, c, back);
        } else {
            const Corner a = corner(front, vertices, stride, t[0]), b = corner(front, vertices, stride, t[1]), c = corner(front, vertices, stride, t[2]);
            shape(a, b, c, back);
        }
    }
    void shape(const Corner& a, const Corner& b, const Corner& c, bool back) {
        const unsigned behind = (a.d < near_) + (b.d < near_) + (c.d < near_);
        if (!behind) triangle(a, b, c, back);
        else if (behind < 3) cut(a, b, c, back);
    }
    void cut(const Corner& a, const Corner& b, const Corner& c, bool back) {
        const Corner* const from[3]{&a, &b, &c};
        Corner to[4];
        unsigned n = 0;
        for (unsigned i = 0; i < 3; ++i) {
            const Corner &p = *from[i], &q = *from[i == 2 ? 0 : i + 1];
            if (p.d >= near_) to[n++] = p;
            if ((p.d >= near_) != (q.d >= near_)) {
                const float t = (near_ - p.d) / (q.d - p.d);
                Corner& s = to[n++];
                s.x = p.x + (q.x - p.x) * t, s.y = p.y + (q.y - p.y) * t, s.d = near_;
                place(s);
            }
        }
        if (n >= 3) triangle(to[0], to[1], to[2], back);
        if (n == 4) triangle(to[0], to[2], to[3], back);
    }
    void triangle(const Corner& a, const Corner& b, const Corner& c, bool back) {
        const float abx = b.sx - a.sx, aby = b.sy - a.sy, acx = c.sx - a.sx, acy = c.sy - a.sy;
        const float area = abx * acy - acx * aby;
        if (back ? area <= 0 : area == 0) return; // Clockwise with y downwards: more than 0
        const Corner *p = &a, *q = &b, *r = &c;
        if (q->sy < p->sy) std::swap(p, q);
        if (r->sy < q->sy) std::swap(q, r);
        if (q->sy < p->sy) std::swap(p, q);
        if (r->sy <= 0.5f || p->sy > kHigh - 0.5f) return;
        const int first = p->sy <= 0.5f ? 0 : upper(p->sy), last = r->sy > kHigh - 0.5f ? kHigh : upper(r->sy);
        if (first >= last) return;
        if (std::min(a.sx, std::min(b.sx, c.sx)) > kWide - 0.5f || std::max(a.sx, std::max(b.sx, c.sx)) <= 0.5f) return;
        const float over = 1 / area;
        const float wx = ((b.w - a.w) * acy - (c.w - a.w) * aby) * over, wy = ((c.w - a.w) * abx - (b.w - a.w) * acx) * over;
        const float most = std::max(a.w, std::max(b.w, c.w)), least = std::min(a.w, std::min(b.w, c.w));
        const std::int32_t along = std::int32_t(std::clamp(wx, -kOne, kOne));
        const float whole = (r->sx - p->sx) / (r->sy - p->sy);
        const float upperSide = q->sy > p->sy ? (q->sx - p->sx) / (q->sy - p->sy) : 0;
        const float lowerSide = r->sy > q->sy ? (r->sx - q->sx) / (r->sy - q->sy) : 0;
        ++drawn_;
        for (int y = first; y < last; ++y) {
            const float at = float(y) + 0.5f;
            const float one = p->sx + (at - p->sy) * whole;
            const float two = at < q->sy ? p->sx + (at - p->sy) * upperSide : q->sx + (at - q->sy) * lowerSide;
            const float left = std::min(one, two), right = std::max(one, two);
            if (right <= 0.5f || left > kWide - 0.5f) continue;
            const int x0 = left <= 0.5f ? 0 : upper(left), x1 = right > kWide - 0.5f ? kWide : upper(right);
            if (x0 >= x1) continue;
            const float w = a.w + (float(x0) + 0.5f - a.sx) * wx + (at - a.sy) * wy;
            std::int32_t now = std::int32_t(std::clamp(w, least, most));
            std::int32_t* to = cell_[y] + x0;
            for (int n = x1 - x0; n; --n, ++to, now += along) if (now > *to) *to = now;
        }
    }
    // The first cell whose middle lies at v or after it
    static int upper(float v) {
        const int n = int(v);          // Above 0.5
        return float(n) + 0.5f >= v ? n : n + 1;
    }
    static constexpr unsigned kKept = 128;
    Matrix view_{};
    float scaleX_{}, scaleY_{}, middleX_{}, middleY_{}, near_{1};
    bool good_{}, done_{}, aimed_{};
    unsigned triangles_{}, drawn_{};
    int tag_[kKept]{};
    Corner kept_[kKept]{};
    std::int32_t cell_[kHigh][kWide]{};
    std::int32_t block_[kDown][kAcross]{};
};
} // namespace render
