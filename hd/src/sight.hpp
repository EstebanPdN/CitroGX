// What of the world is in neither picture of a step: for small things whose vertices are made by the processor, so that
// it need not make them. No console header here: Tools/checks/sight.cpp tries it on a computer.
#ifndef WW_RENDER_SIGHT_HPP
#define WW_RENDER_SIGHT_HPP

#include "matrix.hpp"
#include "record.hpp"

#include <cmath>
#include <cstring>

namespace render {

class Sight {
public:
    // Check every pose requested from Painter::eye(), including the
    // additional positions when a picture covers two or three steps on Old.
    void set(const Eye& e, const float (&origin)[3], unsigned pictures=2) {
        sides(e.view, e.projection, origin, now_);
        part_ = e.moves || e.flat ? 0.5f : 0.f;
        more_ = part_ > 0 && pictures > 2 ? pictures - 2 : 0; // Besides this step's own and the one halfway
        if (e.moves && !e.flat) {
            float between[4][4];
            for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c) between[r][c] = (e.projection[r][c] + e.projectionBefore[r][c]) * 0.5f;
            sides(halfwayView(e.before, e.view), between, origin, halfway_);
        } else std::memcpy(halfway_, now_, sizeof now_);
        if (more_) {
            Matrix back;
            const bool moving=e.moves && !e.flat && inverse(e.view, back);
            for (unsigned i=0;i<more_;++i) {
                const float old=weight_[i]=float(i<more_/2 ? i+1 : i+2)/float(pictures);
                if (!moving) {
                    std::memcpy(between_[i], now_, sizeof now_);
                    continue;
                }
                float p[4][4];
                for (int r=0;r<4;++r)
                    for (int c=0;c<4;++c)
                        p[r][c] = e.projection[r][c]*(1.f-old) + e.projectionBefore[r][c]*old;
                sides(viewAt(e.before,e.view,back,old), p, origin, between_[i]);
            }
        }
    }

    // See render::unseen().
    bool misses(const float (&place)[3], const float (&way)[3], float radius, bool mayStay) const {
        // The GPU counts with 16 bits; the margin is far more than it can be wrong by near the picture.
        const float reach = -(radius * 1.03f + 4.f);
        if (!beyond(now_, place[0], place[1], place[2], reach)) return false;
        if (!beyond(halfway_, place[0] - part_ * way[0], place[1] - part_ * way[1], place[2] - part_ * way[2], reach)) return false;
        if (mayStay && !beyond(halfway_, place[0], place[1], place[2], reach)) return false;
        for (unsigned i=0;i<more_;++i) {
            const float part = weight_[i];
            if (!beyond(between_[i], place[0]-part*way[0], place[1]-part*way[1], place[2]-part*way[2], reach))
                return false;
            if (mayStay && !beyond(between_[i],place[0],place[1],place[2],reach)) return false;
        }
        return true;
    }

private:
    using Sides = float[4][4];       // Left, right, lower, upper; each with a normal of length 1

    static void sides(const Matrix& view, const float (&p)[4][4], const float (&origin)[3], Sides& out) {
        float rows[4][4];            // The projection times the view, for places that count from the origin
        for (int r = 0; r < 4; ++r) {
            for (int c = 0; c < 3; ++c) rows[r][c] = p[r][0] * view.m[0][c] + p[r][1] * view.m[1][c] + p[r][2] * view.m[2][c];
            // The origin is near the eye: first the two, then what is left of them.
            float at[3];
            apply(view, origin, at);
            rows[r][3] = p[r][0] * at[0] + p[r][1] * at[1] + p[r][2] * at[2] + p[r][3];
        }
        for (int side = 0; side < 4; ++side) {
            float* a = out[side];
            for (int c = 0; c < 4; ++c) a[c] = side & 1 ? rows[3][c] - rows[side / 2][c] : rows[3][c] + rows[side / 2][c];
            const float length = std::sqrt(a[0] * a[0] + a[1] * a[1] + a[2] * a[2]);
            if (length > 1e-12f) for (int c = 0; c < 4; ++c) a[c] /= length;
            else a[0] = a[1] = a[2] = 0, a[3] = 1; // Not a side of anything
        }
    }
    static bool beyond(const Sides& sides, float x, float y, float z, float reach) {
        for (const auto& a : sides)
            if (a[0] * x + a[1] * y + a[2] * z + a[3] < reach) return true;
        return false;
    }

    Sides now_, halfway_, between_[4];
    unsigned more_{};
    float weight_[4]{};
    float part_;                     // Of a vertex's movement that the halfway picture takes back
};

} // namespace render

#endif // WW_RENDER_SIGHT_HPP
