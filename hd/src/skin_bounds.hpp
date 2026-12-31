#pragma once

#include "render/native_format.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace render::skin {
namespace detail {
struct Range { float low, high; };
struct Box { Range axis[3]; };

// Check the bits before arithmetic, including under the renderer's -ffast-math.
// With positions and palette <= 2^20 and projection <= 2^12 even the
// absolute sums of both dp4 stages fit the PICA's exponent range.
inline bool bounded(float x, unsigned exponent) {
    static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
    std::uint32_t bits;
    std::memcpy(&bits,&x,sizeof bits);
    return (bits & 0x7fffffffu) <= ((127u+exponent)<<23);
}

// Enclose one shader dp4, including cancellation. Pad each stage separately
// by 64 units of 2^-16 relative to the absolute sum, plus an absolute floor
// for tiny inputs. Assumes f24 truncation or better at each input/op.
inline Range dot(const float (&row)[4], const Box& box) {
    float lo=row[3], hi=row[3], size=1.f+std::fabs(row[3]);
    for (unsigned a=0;a<3;++a) {
        const float x=row[a]*box.axis[a].low, y=row[a]*box.axis[a].high;
        lo+=std::min(x,y);
        hi+=std::max(x,y);
        size+=std::max(std::fabs(x),std::fabs(y));
    }
    const float pad=size/1024.f;
    return {lo-pad,hi+pad};
}

using Projection = float[4][4];
using Matrix = float[3][4];

// Keep only planes that exclude EVERY occupied slot. A single triangle
// can span slots on opposite sides of the screen. Never divide by w.
inline unsigned outside(const Box& local, const Matrix& front, const Projection& p) {
    Box eye;
    for (unsigned a=0;a<3;++a) {
        for (float x:front[a]) if (!bounded(x,20)) return 0;
        eye.axis[a]=dot(front[a],local);
    }
    const float w=dot(p[3],eye).high;
    const Range x=dot(p[0],eye), y=dot(p[1],eye), z=dot(p[2],eye);
    return (x.high < -w ? 1u : 0u) | (x.low > w ? 2u : 0u) |
           (y.high < -w ? 4u : 0u) | (y.low > w ? 8u : 0u) |
           (z.high < -w ? 16u : 0u) | (z.low > 0.f ? 32u : 0u);
}

inline bool fits(std::uint32_t size, std::uint32_t offset, unsigned count, unsigned stride) {
    return offset>=sizeof(native::Model) && offset<=size && count<=(size-offset)/stride;
}

struct Entry {
    const native::Model* model=nullptr;
    const native::Shape* shape;
    const native::Group* group;
    unsigned used, required;
    Box boxes[native::kGroupMatrices];

    // Input records are references into a validated native file, as in
    // Painter::mesh. Additional checks here protect the extra reads.
    bool build(const native::Model& file, const native::Shape& s, const native::Group& g) {
        model=nullptr;
        if (s.stride<20 || s.stride%4 || !g.matrixCount || g.matrixCount>native::kGroupMatrices ||
            !g.indexCount || g.indexCount%3 || g.firstIndex%3 || g.firstIndex>s.indexCount ||
            g.indexCount>s.indexCount-g.firstIndex || s.vertices<file.gpuStart || s.indices<file.gpuStart ||
            !fits(file.size,s.vertices,s.vertexCount,s.stride) || !fits(file.size,s.indices,s.indexCount,2) ||
            !fits(file.size,file.matrixTable,unsigned(g.firstMatrix)+g.matrixCount,2)) return false;
        const auto* base=reinterpret_cast<const unsigned char*>(&file);
        const auto word=[](const unsigned char* p) {
            std::uint16_t value;
            std::memcpy(&value,p,2);
            return unsigned(value);
        };
        required=0;
        for (unsigned i=0;i<g.matrixCount;++i) {
            const unsigned id=word(base+file.matrixTable+2*(g.firstMatrix+i));
            if (id>=unsigned(file.jointCount)+file.envelopeCount) return false;
            required=std::max(required,id+1);
        }
        used=0;
        for (unsigned i=0;i<g.indexCount;++i) {
            const unsigned index=word(base+s.indices+2*(g.firstIndex+i));
            if (index>=s.vertexCount) return false;
            const auto* v=base+s.vertices+index*s.stride;
            const unsigned row=word(v+18);
            if (row%3 || row>=3u*g.matrixCount) return false;
            const unsigned slot=row/3, bit=1u<<slot;
            float xyz[3];
            std::memcpy(xyz,v,sizeof xyz);
            for (unsigned a=0;a<3;++a) {
                const float x=xyz[a];
                if (!bounded(x,20)) return false;
                auto& r=boxes[slot].axis[a];
                if (!(used&bit)) r={x,x};
                else r={std::min(r.low,x),std::max(r.high,x)};
            }
            used|=bit;
        }
        shape=&s;
        group=&g;
        model=&file;
        return true;
    }
};
} // namespace detail

// One optional builder-owned allocation on New. No global storage. Reset
// before EVERY walk, also on address reuse or any possible stream change.
// Only local geometry is shared across materials, poses and passes.
class Cache {
    detail::Entry entries[192];
    unsigned remaining=0;
public:
    void reset(unsigned indexBudget) {
        for (auto& e:entries) e.model=nullptr;
        remaining=indexBudget;
    }

    // immutable means these file records, indices, positions and selectors
    // are frozen for this walk. Pass false on any doubt or CPU deformation.
    // Call after inFront. Both callbacks return references to the exact
    // arrays for this draw: projection(moment), front(moment, paletteSlot).
    template<class ProjectionAt, class FrontAt>
    bool rejects(const native::Model& file, const native::Shape& s, const native::Group& g,
                 bool immutable, unsigned poseCount, unsigned moments,
                 ProjectionAt projection, FrontAt front) {
        if (!immutable || !moments || moments>2 || file.magic!=native::kModelMagic ||
            file.version!=native::kVersion || file.positions || file.positionCount ||
            file.normals || file.normalCount || s.sources ||
            s.matrixKind!=3 || !(s.flags&native::ShapeSkin) || (s.flags&native::ShapeMovement)) return false;
        const auto key=reinterpret_cast<std::uintptr_t>(&g)/sizeof(g);
        auto& e=entries[key % (sizeof entries/sizeof entries[0])];
        if (e.model!=&file || e.shape!=&s || e.group!=&g) {
            if (g.indexCount>remaining) return false;
            remaining-=g.indexCount;
            if (!e.build(file,s,g)) return false;
        }
        if (e.required>poseCount) return false;
        for (unsigned k=0;k<moments;++k) {
            const detail::Projection& p=projection(k);
            for (const auto& row:p) for (float x:row) if (!detail::bounded(x,12)) return false;
            unsigned common=63;
            for (unsigned i=0;i<g.matrixCount;++i) {
                if (!(e.used&(1u<<i))) continue;
                common&=detail::outside(e.boxes[i],front(k,i),p);
                if (!common) return false;
            }
        }
        return true;
    }
};
static_assert(sizeof(Cache)<=128*1024);
} // namespace render::skin
