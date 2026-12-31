#include "shadow_indices.hpp"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>
using namespace render::shadow;

int main() {
    std::mt19937 random(27);
    alignas(32) static std::uint8_t store[1024*1024];
    IndexPool pool;
    unsigned long total=0;
    for(unsigned pass=0;pass<130;++pass) {
        pool.reset(store,sizeof store);
        for(unsigned test=0;test<80;++test) {
            const unsigned triangles=test==0 ? 48000 : random()%580+4;
            const unsigned count=triangles*3;
            std::vector<std::uint16_t> input(count);
            for(auto& el:input) el=std::uint16_t(random());
            ShadowIndices packet;
            if (!packet.prepare(pool,count)) { assert(pool.capacity-pool.used<count*2+triangles+32); break; }
            std::vector<std::uint16_t> expected[kSources],actual[kSources];
            for(unsigned start=0; start<triangles;) {
                const unsigned n=std::min<unsigned>(test==0 ? 1 : random()%40+1,triangles-start);
                unsigned key=test==1?2:random()%(kSources+1);
                if (key<kSources) {
                    assert(packet.append(3*start,3*n,key));
                    expected[key].insert(expected[key].end(),input.begin()+start*3,input.begin()+(start+n)*3);
                }
                start+=n;
                total+=n;
            }
            packet.finish(pool,input.data(),[&](unsigned key,unsigned first,const std::uint16_t* ptr,unsigned amount) {
                assert(key<kSources && amount%3==0 && amount>0);
                if (!ptr) ptr=input.data()+first;
                else {
                    const auto* addr=reinterpret_cast<const std::uint8_t*>(ptr);
                    assert(addr>=store && addr+amount*2<=store+pool.used);
                }
                actual[key].insert(actual[key].end(),ptr,ptr+amount);
            });
            for(unsigned i=0;i<kSources;++i) assert(expected[i]==actual[i]);
            assert(pool.used%32==0 && pool.used<=pool.capacity);
        }
    }
    pool.reset(nullptr,0);
    ShadowIndices t;
    assert(!t.prepare(pool,12));
    pool.reset(store,512);
    assert(!t.prepare(pool,0) && !t.prepare(pool,700) && !t.prepare(pool,13) && t.prepare(pool,15));
    assert(!t.append(0,20,1) && !t.append(0,6,kSources) && !t.append(0,5,1));
    assert(t.append(0,6,1) && !t.append(3,3,1));
    std::printf("%lu triangles checked against unbatched order per light source\n",total);
}
