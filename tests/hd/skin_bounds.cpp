// Host only. Compile with -I Source/render/include -I Source/render/src.
#include "skin_bounds.hpp"
#include <cassert>
#include <cstdio>
#include <random>

namespace {
using render::skin::Cache;
struct Vertex { float xyz[3]; std::int16_t normal[3], row; };
struct File {
    native::Model model{};
    native::Shape shape{};
    native::Group group{};
    std::uint16_t table[4]{0,2,0,1};
    Vertex v[4]{{{0,0,0},{},0},{{0,.2f,0},{},6},{{0,-.2f,0},{},0},{{8,0,0},{},3}};
    std::uint16_t indices[6]{0,1,3,0,1,2};

    File() {
        model.magic=native::kModelMagic;
        model.version=native::kVersion;
        model.size=sizeof(File);
        model.jointCount=2;
        model.envelopeCount=1;
        model.shapeCount=1;
        model.shapes=offsetof(File,shape);
        model.groups=offsetof(File,group);
        model.matrixTable=offsetof(File,table);
        model.gpuStart=shape.vertices=offsetof(File,v);
        shape.indices=offsetof(File,indices);
        shape.vertexCount=4;
        shape.indexCount=6;
        shape.flags=native::ShapeSkin;
        shape.matrixKind=3;
        shape.stride=sizeof(Vertex);
        shape.groupCount=1;
        group={3,3,1,3};
    }
};
struct View {
    float p[4][4]{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    struct Front { float m[3][4]{{1,0,0,2},{0,1,0,0},{0,0,1,-.5f}}; } front[3];
};

// For these small test inputs, also exercise a 16-bit fraction with
// truncation after each operation. This is not a hardware emulator.
double truncate24(double x) {
    float value=float(x);
    std::uint32_t bits;
    std::memcpy(&bits,&value,4);
    bits&=~127u;
    std::memcpy(&value,&bits,4);
    return value;
}

// Independent oracle: transform each indexed vertex, then intersect
// clip outcodes. No local boxes or matrix composition.
bool separated(const File& f, const View& view, bool truncate) {
    const auto round=[&](double v){return truncate ? truncate24(v) : v;};
    const auto add=[&](double sum,double a,double b) {
        return round(sum+round(round(a)*round(b)));
    };
    unsigned common=63;
    for (unsigned i=3;i<6;++i) {
        const auto& v=f.v[f.indices[i]];
        const auto& m=view.front[v.row/3].m;
        double eye[4]{0,0,0,1}, clip[4]{};
        for (unsigned a=0;a<3;++a) {
            eye[a]=round(m[a][3]);
            for (unsigned j=0;j<3;++j) eye[a]=add(eye[a],m[a][j],v.xyz[j]);
        }
        for (unsigned a=0;a<4;++a)
            for (unsigned j=0;j<4;++j) clip[a]=add(clip[a],view.p[a][j],eye[j]);
        const auto [x,y,z,w]=clip;
        common&=(x < -w) | ((x>w)<<1) | ((y < -w)<<2) | ((y>w)<<3) |
                ((z < -w)<<4) | ((z>0)<<5);
    }
    return common!=0;
}
} // namespace

int main() {
    static Cache cache;
    File f;
    View view[2];
    const auto rejects=[&](unsigned moments=1, bool fixed=true, unsigned count=3) {
        return cache.rejects(f.model,f.shape,f.group,fixed,count,moments,
            [&](unsigned k)->auto& { return view[k].p; },
            [&](unsigned k,unsigned slot)->auto& {
                assert(slot==0 || slot==2); // Unused palette entry and unrelated indices.
                return view[k].front[slot].m;
            });
    };
    cache.reset(2);
    assert(!rejects());
    cache.reset(3);
    assert(rejects());
    assert(!rejects(1,false) && !rejects(1,true,2));
    assert(!rejects(0) && !rejects(3));
    view[0].front[2].m[0][3]=-2;
    assert(!rejects()); // Both slots offscreen, triangle crosses the image.
    view[0].front[2].m[0][3]=1;
    assert(!rejects()); // Touching.
    view[0].front[2].m[0][3]=1.00001f;
    assert(!rejects()); // Within the precision guard.
    view[0]=View{};
    view[1].p[0][0]=.25f;
    assert(!rejects(2)); // Same palette, different projection.
    view[1]=View{};
    view[1].front[2].m[0][3]=0;
    assert(!rejects(2));
    view[1].front[0].m[0][3]=view[1].front[2].m[0][3]=-2;
    assert(rejects(2)); // The common plane can change between lists.
    // Malformed input bytes, including when compiling with -ffast-math.
    const std::uint32_t infinity=0x7f800000, nanBits=0x7fc00000;
    std::memcpy(&view[1].front[2].m[1][3],&infinity,4);
    assert(!rejects(2));
    view[1]=View{};
    std::memcpy(&view[1].p[3][3],&nanBits,4);
    assert(!rejects(2));
    view[1]=View{};

    // Same addresses and lengths, new walk. A stale cache would reject.
    f.v[1].xyz[0]=-2;
    cache.reset(3);
    assert(!rejects());
    const auto fallback=[&](auto change) {
        f=File{};
        change();
        cache.reset(6);
        assert(!rejects());
    };
    fallback([&]{ f.shape.sources=1; });
    fallback([&]{ f.model.positions=1; });
    fallback([&]{ f.model.positionCount=4; });
    fallback([&]{ f.shape.flags|=native::ShapeMovement; });
    fallback([&]{ f.model.version=0; });
    fallback([&]{ f.shape.stride=16; });
    fallback([&]{ f.shape.indices=0xfffffff0u; });
    fallback([&]{ f.group.firstIndex=0xffffffffu; });
    fallback([&]{ f.group.matrixCount=21; });
    fallback([&]{ f.table[1]=3; });
    fallback([&]{ f.indices[5]=4; });
    for (int row:{-3,2,9}) fallback([&]{ f.v[1].row=std::int16_t(row); });
    fallback([&]{ std::memcpy(&f.v[2].xyz[1],&nanBits,4); });
    f=File{};
    f.v[1].xyz[0]=100000.f;
    view[0].front[2].m[0][3]=-99998.f;
    cache.reset(3);
    assert(!rejects()); // Severe cancellation, even with a nominal x of 2.

    std::mt19937 rng(7531);
    std::uniform_real_distribution<float> draw(-1.f,1.f);
    unsigned rejected=0;
    for (unsigned trial=0;trial<20000;++trial) {
        for (auto& v:f.v) for (auto& x:v.xyz) x=draw(rng);
        for (auto& a:view) {
            a=View{};
            if (trial%2) {
                a.p[3][2]=-1; a.p[3][3]=0;
                a.p[2][2]=.01f; a.p[2][3]=-.2f;
                a.p[0][2]=draw(rng); a.p[1][0]=draw(rng);
            }
            for (auto& front:a.front) for (auto& row:front.m) {
                for (float& x:row) x=draw(rng);
                row[3]*=8;
            }
        }
        cache.reset(3);
        const unsigned moments=1+(trial/2)%2;
        if (!rejects(moments)) continue;
        ++rejected;
        for (unsigned k=0;k<moments;++k) {
            assert(separated(f,view[k],false));
            assert(separated(f,view[k],true));
        }
    }
    assert(rejected>1000 && rejected<19000);
    std::printf("Skin bounds: %zu bytes, %u/20000 random rejections verified\n",sizeof(Cache),rejected);
}
