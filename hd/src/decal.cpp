#include "render/decal.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace decal {

Pieces::Pieces(unsigned triangles, const float (&aside)[3]) : pose_(render::world()) {
    const auto& origin = render::origin();
    const auto& eye = render::eyePlace();
    for (unsigned i = 0; i < 3; ++i) eye_[i] = eye[i] - origin[i], aside_[i] = aside[i];
    if (!triangles || triangles > UINT32_MAX / (3 * sizeof(render::MovingVertex))) return;
    mark_ = render::vertices<render::MovingVertex>(triangles * 3);
    paint_ = render::vertices<render::MovingVertex>(triangles * 3);
    room_ = mark_ && paint_ ? triangles * 3 : 0;
}

void Pieces::add(const Corner* corner, unsigned count, const float (&normal)[3], float above, float below, const float (&way)[3], std::uint8_t alpha, const std::uint8_t (&color)[4]) {
    if (!corner || count < 3 || count - 2 > (room_ - count_) / 3) return;
    const auto& origin = render::origin();
    const auto along = [&](float x, float y, float z) { return normal[0] * x + normal[1] * y + normal[2] * z; };
    const float ground = along(corner[0].x - origin[0], corner[0].y - origin[1], corner[0].z - origin[2]);
    const float height = along(eye_[0], eye_[1], eye_[2]) - ground; // Of the eye over the piece
    // A low camera can be inside the allowance for steps above a ramp.
    // Keep the mark in front of the eye instead of losing the whole ramp.
    if (height < 1) return;
    above = std::min(above, height - 1);

    float middle[5]{};
    for (unsigned i = 0; i < count; ++i) {
        const Corner& c = corner[i];
        const float v[5]{c.x - origin[0], c.y - origin[1], c.z - origin[2], c.s, c.t};
        for (unsigned k = 0; k < 5; ++k) middle[k] += v[k] / float(count);
    }
    const render::Movement moved = render::movement(way[0], way[1], way[2]);
    render::MovingVertex up[2], down[2]; // The first corner and the last one
    unsigned written = count_; // Commit only if the entire fan projects.
    for (unsigned i = 0; i < count; ++i) {
        const Corner& c = corner[i];
        const float v[5]{c.x - origin[0], c.y - origin[1], c.z - origin[2], c.s, c.t};
        // The paint reaches a little further than the marks, so that none is left over.
        float w[5];
        for (unsigned k = 0; k < 5; ++k) w[k] = v[k] + (v[k] - middle[k]) * 0.02f;
        // Along the line from the eye through the corner, to the height over the ground.
        const auto place = [&](const float* p, float to, render::MovingVertex& out) {
            const float at[3]{p[0] + aside_[0], p[1] + aside_[1], p[2] + aside_[2]};
            const float distance = height - (along(at[0], at[1], at[2]) - ground);
            if (distance < 1) return false; // A displaced sample can cross the eye plane.
            const float by = (height - to) / distance;
            out = {eye_[0] + (at[0] - eye_[0]) * by, eye_[1] + (at[1] - eye_[1]) * by, eye_[2] + (at[2] - eye_[2]) * by, moved, p[3], p[4], {color[0], color[1], color[2], color[3]}};
            return true;
        };
        render::MovingVertex a, b;
        if (!place(v, above, a) || !place(w, -below, b)) return;
        a.color[3] = alpha;
        if (!i) up[0] = a, down[0] = b;
        else if (i > 1) {
            mark_[written] = up[0], mark_[written + 1] = up[1], mark_[written + 2] = a;
            paint_[written] = down[0], paint_[written + 1] = down[1], paint_[written + 2] = b;
            written += 3;
        }
        up[1] = a, down[1] = b;
    }
    const unsigned first = count_;
    count_ = written;
    // The marks lie at one height over the piece, so that its ground is everywhere as many times further from the eye. Of
    // pieces at an angle each has its own number: with one for all, a shadow vanished from the pier beside a sloping board.
    const auto same = [&](const Plane& p) {
        return std::fabs(p.ground - ground) < .5f && normal[0] * p.up[0] + normal[1] * p.up[1] + normal[2] * p.up[2] > .9999f;
    };
    if (planes_ && (same(plane_[planes_ - 1]) || planes_ == std::size(plane_))) {
        plane_[planes_ - 1].end = written;
        return;
    }
    // A place of it, always the same one while the shadow moves a little: what lies there is only looked up once.
    constexpr float kStep = 16;
    Plane& p = plane_[planes_++];
    p = {{normal[0], normal[1], normal[2]}, ground, height, above, {}, first, written};
    for (unsigned c = 0; c < 3; c += 2) p.at[c] = std::round((middle[c] + origin[c]) / kStep) * kStep - origin[c];
    p.at[1] = std::fabs(normal[1]) > .1f ? (ground - normal[0] * p.at[0] - normal[2] * p.at[2]) / normal[1] : middle[1];
}

void Pieces::of(float x, float y, float z) {
    const auto& origin = render::origin();
    place_[0] = x - origin[0], place_[1] = y - origin[1], place_[2] = z - origin[2];
}

void Pieces::mark(const render::Surface* surface, Floor floorUnder) const {
    if (!count_) return;
    for (unsigned n = 0; n < planes_; ++n) {
        const Plane& p = plane_[n];
        // What one sees can lie under the ground that the game walks on, as the planks of a pier.
        float lower = 0, up[3]{p.up[0], p.up[1], p.up[2]};
        if (floorUnder && surface->sunlit && p.up[1] > .5f) {
            const auto& origin = render::origin();
            const float y = p.at[1] + origin[1];
            lower = (y - floorUnder(p.at[0] + origin[0], y, p.at[2] + origin[2], up)) * p.up[1];
        }
        const unsigned end = surface->sunlit ? p.end : count_;
        render::batch(surface, pose_, render::Primitive::Triangles, mark_ + p.first, end - p.first, {{place_[0], place_[1], place_[2]}, (p.height + lower) / (p.height - p.above), {up[0], up[1], up[2]}});
        if (!surface->sunlit) break;
    }
}
void Pieces::paint(const render::Surface* surface) const {
    if (count_) render::batch(surface, pose_, render::Primitive::Triangles, paint_, count_);
}

} // namespace decal
