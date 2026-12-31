// Host safety check for the torch pass, including rapid motion, asymmetric
// camera positions and cache reuse between updates.
#include "lamp_mask.hpp"
#include <cassert>
#include <cstdio>
#include <random>
using namespace render;
namespace {
bool separated(const Matrix& m,const float* light,float reach,const float p[3][3]) {
    for(int a=0;a<3;++a) {
        unsigned lo=0,hi=0;
        for(int j=0;j<3;++j) {
            double d=double(m.m[a][3])-double(light[a]);
            for(int k=0;k<3;++k) d+=double(m.m[a][k])*double(p[j][k]);
            lo+=d<-reach;hi+=d>reach;
        }
        if (lo==3 || hi==3) return true;
    }
    return false;
}
}
int main() {
    std::mt19937 rng(450);
    const auto noise=[&]{return float(int(rng()%200001)-100000)/100000.f;};
    constexpr unsigned count=native::kClusterTriangles;
    float v[count][3][3];
    std::uint16_t ix[3*count];
    for (unsigned i=0;i<count*3;++i) ix[i]=i;
    native::Shape shape{};
    shape.stride=12;
    shape.vertexCount=3*count;
    unsigned rejected=0, reused=0, checks=0, fallback=0;
    for (unsigned step=0;step<8500;++step) {
        const float radius=30.f+std::fabs(noise())*840.f;
        float origin[3],size[3],lamp[3][3];
        Matrix view[3]{};
        for(int i=0;i<3;++i) {
            origin[i]=noise()*(step%10?3500.f:290000.f);
            size[i]=50.f+800.f*std::fabs(noise());
        }
        for(int a=0;a<3;++a) {
            lamp[0][a]=noise()*3000.f;
            lamp[1][a]=lamp[0][a]+noise()*25.f;
            lamp[2][a]=lamp[0][a]+noise()*80.f;
            view[0].m[a][3]=lamp[0][a]+noise()*2600.f;
            for(int k=0;k<3;++k) {
                view[0].m[a][k]=noise()*2.f;
                view[0].m[a][3]-=view[0].m[a][k]*origin[k];
            }
            for(unsigned k=0;k<4;++k) {
                view[1].m[a][k]=view[0].m[a][k]+noise()*(k==3?35.f:.005f);
                view[2].m[a][k]=view[0].m[a][k]+noise()*(k==3?25.f:.01f);
            }
        }
        for(auto& triangle:v) for(auto& p:triangle) for(int i=0;i<3;++i)
            p[i]=origin[i]+noise()*size[i];
        lamps::Volume b[3];
        bool bounded=true;
        for(unsigned j=0;j<3;++j) bounded &= b[j].set(view[j],lamp[j],radius,origin,size);
        if (!bounded) {
            // The probe deliberately includes translations outside 2^20.
            bool large=false;
            for (auto& m:view) for (auto& row:m.m) large |= std::fabs(row[3])>=1048576.f;
            assert(large);
            ++fallback;
            continue;
        }
        const bool two=step%2;
        lamps::Mask mask;
        const auto* second=two?&b[1]:nullptr;
        const auto* data=reinterpret_cast<std::uint8_t*>(v);
        assert(mask.make(ix,data,shape,3*count,b[0],second,origin,size));
        assert(!mask.stale(ix,shape,3*count,b[0],second,origin,size));
        bool fresh=!mask.stale(ix,shape,3*count,b[2],second,origin,size);
        unsigned skipped=0;
        for(unsigned n=0;n<count;++n) {
            ++checks;
            if (!mask.culled(n)) continue;
            assert(separated(view[0],lamp[0],radius,v[n]));
            if (two) assert(separated(view[1],lamp[1],radius,v[n]));
            if (fresh) {
                assert(separated(view[2],lamp[2],radius,v[n]));
                ++reused;
            }
            ++skipped;
        }
        assert(skipped==mask.dropped);
        assert(mask.stale(ix+3,shape,3*count-3,b[0],second,origin,size));
        assert(!mask.make(ix,data,shape,3*count+3,b[0],second,origin,size));
        assert(!mask.make(ix,data,shape,2,b[0],second,origin,size));
        rejected+=skipped;
    }
    assert(rejected>100000 && reused>1000 && fallback>0);
    std::printf("%u lamp triangles checked, %u safe exclusions, %u safely reused\n",checks,rejected,reused);
}
