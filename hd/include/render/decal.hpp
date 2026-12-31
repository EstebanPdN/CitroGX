// Shadows and light that lie on the ground.
//
// The game knows the ground as flat pieces of its collision, the picture shows another, finer ground close to them. The
// GameCube filled a box around the ground with a number in the picture's alpha, one box after another. Here a piece is
// drawn twice, both times over the same pixels: raised towards the eye, where it marks what lies behind it, and sunk
// away from it, where it paints what is marked and lies before it. What is painted lies between the two.
#ifndef CITROGX_HD_DECAL_HPP
#define CITROGX_HD_DECAL_HPP

#include "render/render.hpp"

namespace decal {

struct Corner { float x, y, z; float s, t; }; // In the world

class Pieces {
public:
    // Room for `triangles`; a piece with n corners takes n - 2. `aside`: everything lies this far beside its place, along
    // the ground, for soft edges out of several drawings.
    explicit Pieces(unsigned triangles, const float (&aside)[3] = {0, 0, 0});

    // A piece's corners in order around it. What lies no more than `above` over it and `below` under it, along
    // `normal`, is on it. `alpha` is for the marks' alpha test, `color` for the paint. `way`: how far it moved in the
    // last step. Nothing is drawn of a piece that shows the eye its back or its edge.
    void add(const Corner* corner, unsigned count, const float (&normal)[3], float above, float below, const float (&way)[3], std::uint8_t alpha, const std::uint8_t (&color)[4]);

    // The place in the world whose shadow it is. Marks that the sun has to reach ask for it on the ground under this place,
    // not up where they are drawn: seen from low down that is 40 units nearer to the eye.
    void of(float x, float y, float z);

    // In this order, after all pieces. The surfaces: marks from render::Marks::Set or Count, tested with
    // render::hand::NearerOrSame; paint with Clear or Uncount, tested with Farther. Neither writes depth.
    // An optional ground query lets a port project onto its visual mesh.
    using Floor = float (*)(float x, float y, float z, float (&normal)[3]);
    void mark(const render::Surface* surface, Floor floorUnder = nullptr) const;
    void paint(const render::Surface* surface) const;

    bool empty() const { return !count_; }

private:
    render::MovingVertex* mark_{};
    render::MovingVertex* paint_{};
    unsigned count_{}, room_{};      // Vertices
    const render::Pose* pose_{};
    float eye_[3]{}, aside_[3]{}, place_[3]{}; // From render::origin()
    // Pieces after one another on one plane: its normal, its ground along that, the eye and the marks over it, a place on it,
    // its marks.
    struct Plane { float up[3], ground, height, above, at[3]; unsigned first, end; };
    Plane plane_[8];                 // The last one takes the rest, too
    unsigned planes_{};
};

} // namespace decal

#endif // CITROGX_HD_DECAL_HPP
