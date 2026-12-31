#include "render/shadow_subject.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    using namespace hd::subject;
    const float p[]{-196294.5f,101.6f,319131.4f};
    const float lamp[]{-196320.f,280.f,319127.f};
    float old[3]{};
    for (int n=0;n<16001;++n) {
        const float x=p[0]+.1f*n;
        float at[]{x,173.6f,p[2]};
        focus(at,p);
        if (n<6000) {
            assert(at[0]==p[0] && at[1]==p[1]+45 && at[2]==p[2]);
            float v[3]; local(v,at,lamp);
            assert(v[0]==p[0]-lamp[0] && v[1]==p[1]+45-lamp[1] && v[2]==p[2]-lamp[2]);
        }
        if (n>=12800) assert(at[0]==x && at[1]==173.6f && at[2]==p[2]);
        if (n) for (int i=0;i<3;++i) assert(std::fabs(at[i]-old[i])<.5f);
        for (int i=0;i<3;++i) old[i]=at[i];
    }
    float v[3];
    local(v,p,p);
    assert(v[0]==0 && v[1]<-1 && v[2]==0);
    for (int i=-300;i<=300;++i) {
        const float eye[]{p[0]+i,p[1]-2*i,p[2]+3*i};
        const float sun[]{eye[0]+40000,eye[1]+74000,eye[2]-48000};
        const float moon[]{eye[0]-40000,eye[1]-74000,eye[2]+48000};
        celestial(v,sun,moon,false);
        assert(std::fabs(v[0]+40000)<.05f && std::fabs(v[1]+74000)<.05f && std::fabs(v[2]-48000)<.05f);
        celestial(v,sun,moon,true);
        assert(std::fabs(v[0]-40000)<.05f && std::fabs(v[1]-74000)<.05f && std::fabs(v[2]+48000)<.05f);
    }
    std::puts("Stable focus and light axes across 16,001 aim points and 601 camera positions.");
}
