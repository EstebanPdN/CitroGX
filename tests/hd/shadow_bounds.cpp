#include "render/shadow_bounds.hpp"
#include <cassert>
#include <cstdio>
#include <cstddef>
#include <random>

namespace {
struct Vertex { float pos[3]; short normal[4]; };
struct Corner { float x,y,z,s,t; };
struct Model {
    native::Model data;
    native::Shape shape;
    native::Group group;
    unsigned short table[2], indices[3];
    Vertex v[3];
};
}
int main() {
    Model m{};
    m.data.shapeCount=1; m.data.shapes=offsetof(Model,shape);
    m.data.groups=offsetof(Model,group); m.data.matrixTable=offsetof(Model,table);
    m.shape.vertices=offsetof(Model,v); m.shape.stride=sizeof(Vertex);
    m.shape.indices=offsetof(Model,indices); m.shape.vertexCount=3;
    m.shape.indexCount=m.group.indexCount=3;
    m.shape.groupCount=1; m.group.matrixCount=2;
    m.table[1]=1; m.indices[1]=1; m.indices[2]=2;
    m.v[1].pos[0]=2.f; m.v[2].pos[1]=3.f;
    const render::Matrix matrices[]={{{{1,0,0,1},{0,1,0,2},{0,0,1,3}}},
                                     {{{1,0,0,4},{0,1,0,1},{0,0,1,2}}}};
    render::Pose pose{};
    pose.now=matrices; pose.count=2;
    float light[2][4]={{0.1f,0,0,0},{0,.1f,0,0}};
    for(int skin=0;skin<=1;++skin) {
        m.shape.flags=skin?native::ShapeSkin:0;
        m.v[1].normal[3]=skin?3:0;
        render::shadow::Bounds a;
        assert(a.collect(m.data,0,pose,light));
        const auto result=a.padded(256);
        assert(result.left<.1f && result.right>(skin?.6f:.3f) && result.bottom>.5f);
        assert(result.left>.08f && result.right<(skin?.62f:.32f) && result.bottom<.52f);
        assert(!a.collect(m.data,1,pose,light));
    }
    render::shadow::Bounds b;
    m.v[1].normal[3]=4;
    assert(!b.collect(m.data,0,pose,light));
    m.v[1].normal[3]=0;
    m.indices[0]=4;
    assert(!b.collect(m.data,0,pose,light));
    // Cover all vertices including the bilinear footprint and raster
    // bias, even for a thin rotated caster touching a tile boundary.
    std::mt19937 gen(2834);
    std::uniform_real_distribution<float> random(.02f,.98f);
    unsigned tested=0, trimmed=0;
    m.shape.flags=0;
    m.indices[0]=0;
    for (unsigned j=0;j<100000;++j) {
        for (auto& vertex:m.v) {
            vertex.pos[0]=random(gen)*10-1;
            vertex.pos[1]=random(gen)*10-2;
        }
        render::shadow::Bounds extent;
        assert(extent.collect<true>(m.data,0,pose,light));
        const unsigned resolution=j%2?128:256;
        const auto box=extent.padded(resolution);
        Corner poly[12]{{0,0,1,0,0},{1,0,1,1,0},{1,1,1,1,1},{0,1,1,0,1}};
        int allowance=12;
        const int points=render::shadow::trimCorners(box,poly,4,allowance);
        assert(points>=3 && points<=8 && allowance>=8);
        trimmed+=box.diagonals!=0;
        for (auto& p:m.v) for (float x:{-3.9f,3.9f}) for (float y:{-3.9f,3.9f}) {
            const float u=(p.pos[0]+1)*.1f+x/resolution;
            const float v=(p.pos[1]+2)*.1f+y/resolution;
            if (u<0 || v<0 || u>1 || v>1) continue;
            assert(u>=box.left && u<=box.right && v>=box.top && v<=box.bottom);
            for(int i=0;i<points;++i) {
                auto& a=poly[i];auto& q=poly[(i+1)%points];
                assert((q.s-a.s)*(v-a.t)-(q.t-a.t)*(u-a.s)>-1.e-5f);
                assert(a.x==a.s && a.y==a.t && a.z==1.f);
            }
            ++tested;
        }
    }
    assert(trimmed>80000 && tested>1000000);
    std::printf("%u padded silhouette points, %u clipped windows\n",tested,trimmed);
    std::puts("Projected bounds, joint selection, padding and fallback OK");
}
