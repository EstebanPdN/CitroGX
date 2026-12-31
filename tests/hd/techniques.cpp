#include <citrogx/hd.hpp>
#include <cassert>
#include <limits>

int main() {
    using namespace citrogx::hd;
    render::Hd scene{};
    scene.reach = 1200;
    scene.close = 45;
    scene.gain = 0.5f;
    scene.lamps = 2;
    scene.glow = 64;
    scene.edge = scene.under = scene.rim = 0.25f;
    for (auto& value : scene.round) value = 0.125f;
    scene.lids = 1;
    for (bool enhanced : {false, true}) {
        for (bool wide : {false, true}) {
            for (auto shadows : {Shadows::None, Shadows::Silhouettes, Shadows::Sun, Shadows::SunAndSilhouettes}) {
                for (auto lighting : {Lighting::Material, Lighting::Directional, Lighting::DirectionalAndLamps}) {
                    for (auto filter : {Filtering::Hard, Filtering::SoftIndoors}) {
                        auto p = choose({shadows, lighting, filter, true, false}, scene, enhanced, wide);
                        const bool sun = shadows == Shadows::Sun || shadows == Shadows::SunAndSilhouettes;
                        assert(p.sun == (sun && enhanced && wide));
                        assert(p.fallback == (sun && !p.sun));
                        assert((p.scene.close > 0) == p.sun && (p.scene.reach > 0) == p.sun);
                        // Lids cut the light of the sun map. The contours belong to the light, not to the material.
                        assert(p.scene.lids == (p.sun ? 1 : 0));
                        const bool contours = enhanced && lighting != Lighting::Material;
                        assert(p.scene.edge == (contours ? 0.25f : 0.f) && p.scene.under == p.scene.edge &&
                               p.scene.rim == p.scene.edge && p.scene.round[2] == p.scene.edge / 2);
                        assert(p.scene.lamps == (enhanced && lighting == Lighting::DirectionalAndLamps ? 2 : 0));
                        assert(p.scene.gain == (enhanced && lighting != Lighting::Material ? 0.5f : 0.f));
                        assert(p.scene.glow == (enhanced ? 64 : 0));
                        assert(p.jointBounds == enhanced && !p.faceCulling);
                        assert(p.softIndoors == (filter == Filtering::SoftIndoors));
                        const unsigned expected = shadows == Shadows::None ? 0 :
                            !p.sun ? 8 : shadows == Shadows::Sun ? 0 : 6;
                        assert(p.silhouettes == expected);
                    }
                }
            }
        }
    }
    // A scene without a map of the sun keeps the projected silhouettes.
    scene.reach = 0;
    const auto none = choose({Shadows::Sun, Lighting::Directional, Filtering::Hard, false, true}, scene, true, true);
    assert(!none.sun && none.fallback && none.silhouettes == 8 && !none.scene.close && !none.scene.lids);
    assert(none.scene.gain == 0.5f && none.faceCulling && !none.jointBounds);
    const auto bad = render::movement(1, std::numeric_limits<float>::quiet_NaN(), -1);
    assert(!bad.x && !bad.y && !bad.z);
}
