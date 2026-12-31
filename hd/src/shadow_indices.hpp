#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace render::shadow {
constexpr unsigned kSources = 18;    // Painter::SunSource, which checks it

// Regroup opaque, depth-writing triangles of one static material by shadow
// source. A group keeps its original winding, visibility and within-source
// order. No allocations, no partial triangles and no off-screen indices.
// The caller supplies the unused aligned gap of a completed frame record.
// Its lifetime already covers the GPU reads of both pictures of the step.
struct IndexPool {
    std::uint8_t* begin{};
    std::size_t used{}, capacity{};
    void reset(std::uint8_t* memory, std::size_t size) {
        begin=memory;
        used=0;
        capacity=size;
    }
};

class ShadowIndices {
    using u16=std::uint16_t;
    using u8=std::uint8_t;
    static constexpr unsigned types=kSources;
    u8* byTriangle{};
    unsigned length{}, count[types]{}, first{}, last{}, only=types;
    bool continuous=true;
public:
    bool prepare(IndexPool& pool, unsigned indices) {
        if (!pool.begin || indices<12 || indices%3 || indices>(pool.capacity-pool.used)/sizeof(u16)) return false;
        const std::size_t bytes=indices*sizeof(u16);
        if (bytes+indices/3+32>pool.capacity-pool.used) return false;
        length=indices;
        byTriangle=pool.begin+pool.used+bytes;
        std::memset(byTriangle,0xff,indices/3);
        return true;
    }
    bool append(unsigned start, unsigned amount, unsigned source) {
        if (source>=types || start>length || amount>length-start ||
            start%3 || amount%3 || !amount || start<last) return false;
        if (only==types) { only=source; first=start; }
        else continuous &= only==source && start==last;
        count[source]+=amount;
        last=start+amount;
        if (amount==3) byTriangle[start/3]=u8(source);
        else std::memset(byTriangle+start/3,int(source),amount/3);
        return true;
    }
    template<typename Emit>
    void finish(IndexPool& pool, const u16* indices, Emit emit) const {
        if (only==types) return;
        if (continuous) { emit(only,first,nullptr,last-first); return; }
        auto* dest=reinterpret_cast<u16*>(pool.begin+pool.used);
        u16* at[types];
        unsigned total=0;
        for (unsigned i=0;i<types;++i) {
            at[i]=dest+total;
            total+=count[i];
        }
        for (unsigned n=first/3;n<last/3;++n) {
            const auto which=byTriangle[n];
            if (which>=types) continue;
            std::memcpy(at[which],indices+3*n,3*sizeof(u16));
            at[which]+=3;
        }
        pool.used+=(total*sizeof(u16)+31)&~std::size_t(31);
        for(unsigned i=0;i<types;++i)
            if (count[i]) emit(i,0,at[i]-count[i],count[i]);
    }
};
}
