// Conservative clipping must reject a triangle for *both* pictures, even
// when the centre and field of view change independently. Include large
// world translations and thin clusters near the four sides.
#include "receiver_clip.hpp"
#include <cassert>
#include <cstdio>
#include <random>

using namespace render;
using namespace render::visibility;
static bool separated(const Frustum::Planes& planes,const float (&v)[3][3]) {
    for (unsigned i=0;i<4;++i) {
        bool all=true;
        for (const auto& point : v) {
            const auto* p=planes[i];
            const double x=double(p[0])*point[0]+double(p[1])*point[1]+double(p[2])*point[2]+p[3];
            all &= x < -1.0;
        }
        if (all) return true;
    }
    return false;
}
int main() {
    std::mt19937 g(8837);
    const auto noise=[&] { return std::uniform_real_distribution<float>(-1,1)(g); };
    int skipped=0,reused=0,pairs=0;
    for (unsigned trial=0;trial<24000;++trial) {
        float c[3],r[3];
        for (int i=0;i<3;++i) {
            c[i]=noise()*(trial%10 ? 2400.f : 300000.f);
            r[i]=std::fabs(noise())*2500.f;
        }
        Frustum::Planes a{},b{},m{},n{};
        for (int i=0;i<4;++i) {
            float d=0;
            for (int j=0;j<3;++j) {
                a[i][j]=noise()*3.f;
                b[i][j]=a[i][j]+noise()*.19f;
                d-=a[i][j]*c[j];
            }
            a[i][3]=d+noise()*3500.f; b[i][3]=a[i][3]+noise()*75.f;
            for (int j=0;j<4;++j) {
                m[i][j]=a[i][j]+noise()*(j==3 ? 32.f : .008f);
                n[i][j]=b[i][j]+noise()*(j==3 ? 32.f : .008f);
            }
        }
        SidePlanes mask;
        const bool both=trial&1;
        mask.set(a,both?&b:nullptr,c,r);
        const bool ok=mask.contains(m,c,r) && (!both || mask.contains(n,c,r));
        reused+=ok;
        for (int t=0;t<48;++t) {
            float p[3][3];
            for (auto& v:p) for (int j=0;j<3;++j) v[j]=c[j]+noise()*r[j];
            if (!mask.outside(p)) continue;
            ++skipped;
            assert(separated(a,p) && (!both || separated(b,p)));
            if (ok) assert(separated(m,p) && (!both || separated(n,p)));
            if (both) ++pairs;
        }
    }
    assert(reused>5000 && skipped>100000 && pairs>50000);
    std::printf("%d safe exclusions, %d with two pictures, %d reused masks\n",skipped,pairs,reused);
}
