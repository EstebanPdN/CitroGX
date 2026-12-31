// How a lamp's light falls, after the Wii U's: for the painter, which draws it, and for whoever needs to know how bright a
// place is.
#ifndef WW_RENDER_LAMP_HPP
#define WW_RENDER_LAMP_HPP

#include <algorithm>
#include <cmath>

namespace render {

// The Wii U's lamps light a surface by the cosine of the angle. As a colour, nearly the root of light, a tenth of it is a third:
// what a lamp only grazes, as its own stand below the flame, is not black. A straight line comes close to that root. Its two
// numbers, for the cosine and for how far the lamp is in front of the surface, in reaches of the lamp:
struct LampFacing { float least, more; };
constexpr LampFacing kLampAngle{.19f, 1.f}, kLampAbove{.21f, 3.4f};
// Light is added as light, not as colour: what is bright already takes less of it, and what a dark room has of its own
// all but drowns in a stronger light. (a^2.2 + b^2.2)^(1/2.2) is nearly b less a part of a, added to a: without that the
// ground around each torch was pale, its blue half as strong again as on the Wii U.
constexpr float kLampDrowned = .42f;
// What is left so far away along one axis, in reaches of the lamp. Those of the three axes are multiplied.
inline float lampLeft(float away) { return std::max((std::exp(-2.6f * away * away) - 0.08f) / 0.92f, 0.f); }

// What a lamp adds to a white level ground, as the painter's stages have it (Painter::lampLight): `way` leads to the lamp,
// `light` is its colour, `shade` what the ground has without the sun, all of 1.
inline float lampOnGround(const float (&way)[3], float reach, float light, float shade) {
    const float away = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (away >= reach || way[1] <= 0) return 0;
    const float facing = std::min(kLampAngle.least + kLampAngle.more * way[1] / away, 1.f) * std::min(kLampAbove.least + kLampAbove.more * way[1] / reach, 1.f);
    const float left = lampLeft(way[0] / reach) * lampLeft(way[1] / reach) * lampLeft(way[2] / reach);
    return std::max(2 * facing * left * light - kLampDrowned * shade, 0.f);
}

} // namespace render

#endif // WW_RENDER_LAMP_HPP
