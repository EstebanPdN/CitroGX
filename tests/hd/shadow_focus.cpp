#include "shadow_focus.hpp"
#include <cassert>

int main() {
    using namespace render;
    using namespace render::shadow;
    for (int a=0;a<360;++a) {
        float last[3]{};
        for (int b=-100;b<=100;++b) {
            const float angle=b*.011f, horizontal=std::sin(angle);
            float ray[]{horizontal*std::sin(a*.01745329f),-std::cos(angle),horizontal*std::cos(a*.01745329f)};
            float right[3], up[3];
            stationaryGrid(ray,right,up);
            const auto dot=[](const float* u,const float* v) { return u[0]*v[0]+u[1]*v[1]+u[2]*v[2]; };
            assert(std::fabs(dot(right,right)-1)<1e-5 && std::fabs(dot(up,up)-1)<1e-5);
            assert(std::fabs(dot(ray,right))<1e-5 && std::fabs(dot(ray,up))<1e-5);
            assert(std::fabs(dot(right,up))<1e-5 && !right[2]);
            if (b!=-100) assert(dot(right,last)>.999f);
            std::copy(right,right+3,last);
        }
    }
    Matrix sun = kUnit;
    sun.m[0][0] = sun.m[1][1] = 1.f / (2*radius);
    const float origin[]{-194300, 250, 315514}, zero[3]{};
    const float cliff[]{1754, 1750, 2161}, plank[]{190, 24, 106};
    const float edge[]{radius, 0, 0}, outside[]{radius+200, 0, 0};
    const auto grid = receiver(sun, kUnit, origin, origin);
    assert(bounds(grid, zero, cliff) == Coverage::Partial);
    assert(bounds(grid, zero, plank) == Coverage::Inside);
    assert(bounds(grid, outside, plank) == Coverage::Outside);
    assert(inside(grid, zero) && !inside(grid, edge));

    // Both passes cover exactly the same geometry. Never use an
    // out-of-map vertex even on triangles that cover the subject.
    const float across[3][3]{{-1650,-600,0},{830,-600,0},{0,850,0}};
    const float near[3][3]{{-100,-180,0},{120,80,0},{170,0,0}};
    assert(cascade.triangle(grid,across)==0);
    assert(cascade.triangle(grid,near)==1);
    float last=1;
    for (int i=0;i<=1700;++i) {
        auto moved=grid;
        moved.m[0][3]=i/(2.f*radius);
        const float weight=cascade.triangle(moved,near);
        assert(weight<=last && weight>=last-.01f);
        if (i<=145) assert(weight==1);
        if (i>=1100) assert(weight==0);
        last=weight;
    }
    // A crown can overlap a light window even with its root outside.
    const float window[2][2]{{-1,1},{-1,1}}, crown[]{.25f,.8f,.25f};
    Matrix tree=kUnit;
    tree.m[0][3]=1.2f;
    assert(overlaps(tree,zero,crown,window));
    tree.m[0][3]=1.3f;
    assert(!overlaps(tree,zero,crown,window));

    // An orthographic cache recenter changes the translation, never the
    // coverage decision. A rotated and scaled model must include its origin.
    Matrix model{{{0,0,-2,origin[0]}, {0,1,0,origin[1]}, {1,0,0,origin[2]}}};
    sun.m[0][3] = 321.f;
    sun.m[1][3] = -63.f;
    const float local[]{0,0,200}, farEnd[]{0,0,60};
    const auto rotated = receiver(sun, model, local, origin);
    assert(inside(rotated, zero) && !inside(rotated, farEnd));
    assert(bounds(rotated, zero, plank) == Coverage::Partial);
    static_assert(limit + 0.1f + 4.f/512 < 0.5f);

    // Walk back and forth on the split at sea coordinates. Keep the
    // selected map until the player really crosses, then reset on a cut.
    float focus[3]{}, person[]{origin[0], origin[1], origin[2]};
    follow(focus, person, false);
    const float seam[]{limit*2*radius-1, 0, 0};
    for (int i = 0; i < 100; ++i) {
        person[0] = origin[0] + (i % 2 ? 6 : -6);
        follow(focus, person, true);
        assert(inside(receiver(sun, kUnit, origin, focus), seam));
    }
    person[0] = origin[0] - 36;
    follow(focus, person, true);
    assert(!inside(receiver(sun, kUnit, origin, focus), seam));
    person[0] = origin[0] + 400;
    follow(focus, person, true);
    assert(focus[0] == person[0]);
    follow(focus, origin, false);
    assert(focus[0] == origin[0]);

    float lo = 0.6f, hi = 0.9f;
    includeSubject(lo, hi, -0.2f, 0.35f);
    assert(lo <= -0.55f && hi == 0.9f);
    includeSubject(lo, hi, 0.7f, 0.3f);
    assert(lo <= -0.55f && hi == 1.f);

    // A narrow part rotated relative to the world, aligned with the light.
    // Two successive axis-aligned boxes would enlarge it beyond the rim.
    constexpr float c = 0.70710678f, scale = c / 228.f;
    const Matrix joint{{{c,-c,0,0},{c,c,0,0},{0,0,1,0}}};
    const Matrix light{{{scale,scale,0,0},{-scale,scale,0,0},{0,0,1,0}}};
    const auto close = receiver(light, joint, zero, zero);
    const float part[]{100,20,5}, clipped[]{111,20,5};
    assert(bounds(close,zero,part,0.48f) == Coverage::Inside);
    assert(bounds(close,zero,clipped,0.48f) == Coverage::Partial);

    // Clockwise rock face looking toward +Z, a level deck and a small prop.
    const float wall[3][3]{{0,0,0},{0,500,0},{400,0,0}};
    const float floor[3][3]{{0,0,0},{400,0,0},{0,0,500}};
    const float small[3][3]{{0,0,0},{0,60,0},{40,0,0}};
    const float away[]{0,-0.8f,0.6f}, toward[]{0,-0.8f,-0.6f};
    assert(lookup(kUnit,wall,away)==Lookup::None);
    assert(lookup(kUnit,wall,toward)!=Lookup::None);
    const float grazingSun[]{0,-0.935f,-0.355f}, lowSun[]{0,-0.45f,-0.893f};
    assert(lookup(kUnit,wall,grazingSun)!=Lookup::None); // It gets a third of the light
    assert(lookup(kUnit,wall,lowSun)!=Lookup::None);
    // A smooth wall goes on behind this face: a corner of it still looks at the light. A flat one does not.
    const std::int16_t back[]{0,0,native::kNormalOne}, side[]{0,8192,-14189};
    const std::int16_t *const flat[]{back,back,back}, *const smooth[]{back,back,side};
    assert(lookup(kUnit,wall,away,flat)==Lookup::None);
    assert(lookup(kUnit,wall,away,smooth)!=Lookup::None);
    assert(lookup(kUnit,floor,lowSun)!=Lookup::None);
    const float ramp[3][3]{{0,0,0},{400,0,0},{0,250,500}};
    assert(lookup(kUnit,ramp,toward)!=Lookup::None);
    assert(lookup(kUnit,floor,away)!=Lookup::None);
    assert(lookup(kUnit,small,away)!=Lookup::None);
    // The light runs along the wall: a long step, whatever its corners look at. Not where it is behind, nor on a floor.
    const float along[]{0,-0.995f,-0.0998f}, behind[]{0,-0.995f,0.0998f};
    assert(lookup(kUnit,wall,along)==slope(kSlopes-1) && lookup(kUnit,wall,along,smooth)==slope(kSlopes-1));
    // Halfway to it, with corners that look straight at the light: only as far as the face needs.
    const float half[]{0,-0.888f,-0.46f};
    const std::int16_t ahead[]{0,14548,-7536};
    const std::int16_t *const bright[]{ahead,ahead,ahead};
    assert(lookup(kUnit,wall,half)==Lookup::Usual && lookup(kUnit,wall,half,bright)==slope(0));
    assert(lookup(kUnit,wall,behind,smooth)==Lookup::Usual && lookup(kUnit,wall,toward)==Lookup::Usual);
    assert(lookup(kUnit,small,along)==Lookup::Usual && lookup(kUnit,floor,lowSun)==Lookup::Usual);
    const float sideways[]{-0.6f,-0.8f,0};
    assert(lookup(model,wall,sideways)==Lookup::None);
}
