#include "shadow_history.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>
#include <array>

int main() {
    render::shadow::History last;
    std::mt19937 rng(2183);
    std::vector<unsigned char> current, saved;
    unsigned repeats=0, full=0;
    for (unsigned i=0;i<16000;++i) {
        if (i%11==0) {
            current.resize(rng()%18000);
            for (auto& x:current) x=rng();
        } else if (i%5==0 && !current.empty()) {
            current[rng()%current.size()]^=1u;
        } else if (i%7==0) {
            current.resize(rng()%16700);
        }
        if (i%17==0) {
            last.reset();
            saved.clear();
        }
        last.begin();
        bool complete=true;
        for (unsigned at=0;at<current.size();) {
            const unsigned n=std::min<unsigned>(1+rng()%1024,current.size()-at);
            if (!last.put(current.data()+at,n)) { complete=false; break; }
            at+=n;
        }
        const bool matches=last.finish();
        assert(complete==(current.size()<=16384));
        assert(matches==(!saved.empty() && saved==current));
        if (matches) ++repeats;
        if (complete) saved=current;
        else { saved.clear(); ++full; }
    }
    assert(repeats>4000 && full>500);
    last.begin();
    const unsigned frame=41;
    assert(last.put(frame));
    assert(!last.put(nullptr,17));
    assert(!last.finish());
    last.begin();
    assert(last.put(frame));
    assert(!last.finish());
    last.begin();
    assert(last.put(frame));
    assert(last.finish());
    std::printf("16000 lists, %u exact matches, %u oversized fallbacks\n",repeats,full);
    using namespace render;
    std::array<std::array<float,5>,40> model;
    using Point=std::array<float,2>;
    std::vector<Point> prior,now;
    shadow::Footprint oldArea;
    unsigned total=0;
    const auto unit=[&] { return float(int(rng()%200001)-100000)*.00001f; };
    for (int i=0;i<20000;++i) {
        for (auto& p:model) for (auto& x:p) x=unit()*135.f;
        shadow::RepeatedBox box;
        assert(box.measure(reinterpret_cast<const unsigned char*>(model.data()),model.size(),sizeof model[0]));
        assert(!box.measure(reinterpret_cast<const unsigned char*>(model.data()),model.size(),8));
        Matrix m=kUnit;
        for (auto& row:m.m) {
            for (auto& x:row) x=unit()*.002f;
            row[3]=unit()*1.4f;
        }
        shadow::Footprint area;
        now.clear();
        // Include the last frame in the coverage check, even on removal.
        if (i%9) {
            assert(area.add(m,box));
            for (const auto& p:model) {
                Point point{};
                for (unsigned j=0;j<2;++j) {
                    const auto* r=m.m[j];
                    point[j]=256*(1+r[0]*p[0]+r[1]*p[1]+r[2]*p[2]+r[3]);
                }
                now.push_back(point);
            }
        }
        std::uint32_t from[2]{25,65},to[2]{477,503};
        const bool valid=area.crop(oldArea,512,from,to);
        for (auto set:{&prior,&now}) for (auto point:*set) {
            if (point[0]<25 || point[0]>477 || point[1]<65 || point[1]>503) continue;
            for (unsigned j=0;j<2;++j) assert(valid && point[j]>=from[j] && point[j]<=to[j]);
            ++total;
        }
        prior=now;
        oldArea=area;
    }
    std::printf("%u projected points inside both generations of the shadow window\n",total);
}
