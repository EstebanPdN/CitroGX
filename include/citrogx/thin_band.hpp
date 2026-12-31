// Ribbons, ropes and trails that are thinner than a pixel. The GPU draws a pixel only if a triangle covers its
// middle, so such a band falls apart into dots. Make it as wide as a pixel and fainter in proportion.
// The header has no other dependency. Use it with either scene renderer or with your own vertices.
#ifndef CITROGX_THIN_BAND_HPP
#define CITROGX_THIN_BAND_HPP

#include <algorithm>
#include <cmath>

namespace citrogx::thin {

// The eye, its forward direction of length 1, and the width of a pixel at a distance of 1 from the eye.
// CitroGX::HD fills all three with render::lens(). For a perspective matrix, `pixel` is
// 2 / (projection[1][1] * height of the screen in pixels).
struct Lens {
    float eye[3], ahead[3], pixel;
};

constexpr float kWidth = 1.25f;   // The least width, in pixels.
constexpr float kMost = 5;        // Times its own width, so a band that ends in a point keeps its point.
constexpr float kFaintest = .3f;  // The least opacity that widen() returns.

// Move the two edges of a band apart at one place. `along` is the direction of the band there, of any length.
// Edge is any type with float x, y and z, in the space of the lens. The middle stays in its place.
// Returns the factor for the alpha of both vertices: 1 if the band was wide enough and did not change.
template <class Edge> float widen(Edge& one, Edge& other, const float (&along)[3], const Lens& lens) {
    const float middle[3]{(one.x + other.x) * .5f - lens.eye[0], (one.y + other.y) * .5f - lens.eye[1],
                          (one.z + other.z) * .5f - lens.eye[2]};
    const float depth = middle[0] * lens.ahead[0] + middle[1] * lens.ahead[1] + middle[2] * lens.ahead[2];
    if (!(depth > 0)) {
        return 1;
    }
    const float across[3]{one.x - other.x, one.y - other.y, one.z - other.z};
    // This direction is at a right angle to the band and to the view. Only the width along it is visible.
    const float side[3]{along[1] * middle[2] - along[2] * middle[1], along[2] * middle[0] - along[0] * middle[2],
                        along[0] * middle[1] - along[1] * middle[0]};
    const float square = side[0] * side[0] + side[1] * side[1] + side[2] * side[2];
    const float seen = across[0] * side[0] + across[1] * side[1] + across[2] * side[2];
    const float need = kWidth * lens.pixel * depth;
    if (seen * seen >= need * need * square) {
        return 1; // Wide enough, or the band runs straight towards the eye.
    }
    const float whole = std::sqrt(across[0] * across[0] + across[1] * across[1] + across[2] * across[2]);
    const float length = std::sqrt(square), now = std::fabs(seen) / length, to = std::min(need, kMost * whole);
    if (!(now < to)) {
        return 1;
    }
    const float out = std::copysign((to - now) * .5f / length, seen);
    one.x += side[0] * out;
    one.y += side[1] * out;
    one.z += side[2] * out;
    other.x -= side[0] * out;
    other.y -= side[1] * out;
    other.z -= side[2] * out;
    return kFaintest + (1 - kFaintest) * now / to;
}

} // namespace citrogx::thin

#endif
