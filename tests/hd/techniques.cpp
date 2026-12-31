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
    const auto bad = render::movement(1, std::numeric_limits<float>::quiet_NaN(), -1);
    assert(!bad.x && !bad.y && !bad.z);
}
