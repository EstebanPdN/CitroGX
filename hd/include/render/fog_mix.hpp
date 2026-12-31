// The fog of the HD mode.
//
// The Wii U adds light: where the GameCube's fog has the share f, it leaves 1 - f f of a thing's light and adds f f of
// the fog's. Our pictures hold colours, nearly the roots of the light, and the PICA mixes those. The share of the fog's
// colour that comes to the same depends on how bright the fog is beside the thing: with a bright fog the mix is brighter
// than one of colours, so the fog has to come sooner, and with a dark one later.
//
// That share is an image, along s by f and along t by the brightness. It is right for all three colours together. What
// each of them is off by goes into the fog's colour: it is chosen for a distance where most of a thing is seen.
//
// Added light also takes a thing's contrast: what is dark in an image gets more of it than what is bright. A mix of
// colours that is right for the mean leaves too much, and a room's end stands there as if there were no fog. So more of
// a colour nearer to the thing's own is mixed in: the fog's distance is stretched until the image gives that share.
#ifndef WW_RENDER_FOG_MIX_HPP
#define WW_RENDER_FOG_MIX_HPP

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>

namespace render::fogmix {

constexpr unsigned kRows = 8;        // From a quarter as bright as the thing to 4.6 times
constexpr float kLeast = .25f, kStep = .6f;

inline float brightnessOf(float row) { return kLeast * std::exp2(kStep * row); }
inline float rowOf(float brightness) {
    const auto word = std::bit_cast<std::uint32_t>(std::max(brightness, kLeast) / kLeast);
    const float part = std::bit_cast<float>((word & 0x7FFFFF) | 0x3F800000) - 1; // The logarithm, within 0.01
    const float log = float(int(word >> 23) - 127) + part * (1.3465f - .3465f * part);
    return std::min(log / kStep, float(kRows - 1));
}

// How much of the fog's colour, for its share of the light ff = f f.
inline float share(float ff, float brightness) {
    if (std::fabs(brightness - 1) < .02f) return ff;
    return (1 - std::sqrt(std::max(1 + ff * (brightness * brightness - 1), 0.f))) / (1 - brightness);
}

// The colour that a fog needs, so that with this share of it a thing of the colour `own` looks as if light were added.
inline float colour(float fog, float own, float ff, float share) {
    const float right = std::sqrt((1 - ff) * own * own + ff * fog * fog);
    return std::clamp((right - (1 - share) * own) / share, 0.f, 1.f);
}

// The share that takes as much contrast as added light does, of something that ends where the fog has the share `far`.
inline float whole(float far, float brightness) {
    const float ff = .5625f * far * far, wanted = 1 - (1 - ff) / std::sqrt(1 + ff * (brightness * brightness - 1));
    const float plain = share(far * far, brightness);
    return std::clamp(plain * wanted / share(ff, brightness), plain, 1.f);
}

// The same for something that is black in one place and glows in the next, like the cracks of a boss of fire: the share that is
// right for both, with the fog's colour for black (colour() of 0). The fog alone lies on the black, and it is far more than
// a mix that is right for a middle brightness gives it.
inline float glowing(float far, float brightness) {
    return std::clamp(1 - std::sqrt(1 + far * far * (brightness * brightness - 1)) + far * brightness, .02f, 1.f);
}

// Where the image has a share: `share` backwards.
inline float placeOf(float share, float brightness) { return std::sqrt(share * (2 + share * (brightness - 1)) / (brightness + 1)); }

// The vertex program has f (1 - b + b f) in place of the image: this b meets it at 0.6.
inline float bend(float brightness) { return std::clamp((1 - share(.36f, brightness) / .6f) / .4f, 0.f, 1.6f); }

} // namespace render::fogmix

#endif // WW_RENDER_FOG_MIX_HPP
