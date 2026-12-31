#pragma once
#include <cmath>

namespace hd::subject {
// Inside the near map, a change of aim must not move the caster. For
// a shot centred elsewhere, ease continuously towards the new subject.
inline void focus(float (&at)[3], const float (&player)[3]) {
    const float dx=at[0]-player[0], dy=at[1]-player[1], dz=at[2]-player[2];
    const float distance2=dx*dx+dy*dy+dz*dz;
    constexpr float start=640.f, end=1280.f;
    if (distance2 >= end*end) return;
    float t=0;
    if (distance2 > start*start) {
        const float u=(std::sqrt(distance2)-start)/(end-start);
        t=u*u*(3.f-2.f*u);
    }
    for (unsigned i=0;i<3;++i) {
        const float center=player[i]+(i==1 ? 45.f : 0.f);
        at[i]=center+t*(at[i]-center);
    }
}

// setSunpos places the two bodies at opposite offsets from a common
// observer. Taking their difference cancels the camera translation even
// when the light position on a moving camera is from the preceding tick.
inline void celestial(float (&ray)[3], const float (&sun)[3], const float (&moon)[3], bool night) {
    for (unsigned i=0;i<3;++i) ray[i]=(sun[i]-moon[i])*(night ? .5f : -.5f);
}

inline void local(float (&ray)[3], const float (&at)[3], const float (&lamp)[3]) {
    float length2=0;
    for (unsigned i=0;i<3;++i) {
        ray[i]=at[i]-lamp[i];
        length2+=ray[i]*ray[i];
    }
    if (length2 <= 1.f) {
        ray[0]=ray[2]=0.f;
        ray[1]=-2.f;
    }
}
} // namespace hd::subject
