// Select techniques independently. The application still submits the geometry for each shadow.
#pragma once
#include <render/hand.hpp>
#include <render/shadow_atlas.hpp>

namespace citrogx::hd {

using ::render::Profile;
enum class Shadows { None, Silhouettes, Sun, SunAndSilhouettes };
enum class Lighting { Material, Directional, DirectionalAndLamps };
enum class Filtering { Hard, SoftIndoors };

struct Techniques {
    Shadows shadows = Shadows::Silhouettes;
    Lighting lighting = Lighting::Material;
    Filtering filtering = Filtering::SoftIndoors;
    bool jointBounds = false;
    bool faceCulling = true;
};

struct Plan {
    ::render::Hd scene;
    unsigned silhouettes;
    bool sun;
    bool fallback;
    bool jointBounds;
    bool faceCulling;
    bool softIndoors;

    // Once after beginStep(). Keep slots returned by atlas::assign for both passes.
    void apply() const;
};

// A narrow atlas cannot hold the sun cache. A missing sun never disables ordinary
// material lighting. When falling back the caller can still draw projected silhouettes.
constexpr Plan choose(Techniques t, ::render::Hd scene, bool enhanced, bool wideAtlas) {
    const bool requested = t.shadows == Shadows::Sun || t.shadows == Shadows::SunAndSilhouettes;
    const bool sun = requested && enhanced && wideAtlas && scene.reach > 0;
    const bool fallback = requested && !sun;
    const bool outlines = fallback || t.shadows == Shadows::Silhouettes ||
                          t.shadows == Shadows::SunAndSilhouettes;
    if (!enhanced) {
        scene = {};
    }
    if (!sun) {
        scene.reach = scene.close = 0;
        scene.lids = 0;
    }
    if (t.lighting != Lighting::DirectionalAndLamps) {
        scene.lamps = 0;
    }
    if (t.lighting == Lighting::Material) {
        scene.gain = scene.edge = scene.under = scene.rim = 0;
        for (auto& value : scene.round) value = 0;
    }
    return {scene, outlines ? (sun ? ::render::kSunnySilhouettes : ::render::kSilhouettes) : 0,
            sun, fallback, enhanced && t.jointBounds, t.faceCulling,
            t.filtering == Filtering::SoftIndoors};
}

inline Plan choose(Techniques t, const ::render::Hd& scene) {
    const auto* atlas = ::render::silhouettes();
    return choose(t, scene, ::render::hdReady(), atlas && atlas->width == 512);
}

} // namespace citrogx::hd
