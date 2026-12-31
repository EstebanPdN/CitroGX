#include <citrogx/hand.hpp>
#include <citrogx/mip_range.hpp>
#include <citrogx/shadow_cascade.hpp>
#include <cstdio>
#include <limits>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "failed line %d: %s\n", __LINE__, #x); return 1; } } while (false)

int main() {
    using namespace citrogx;
    using namespace citrogx::native;
    constexpr shadow::Cascade split{.25f, .38f};
    static_assert(split.fits(.1f, 6.f/512));
    static_assert(!split.fits(.12f, 6.f/512));
    constexpr Matrix identity{{{1,0,0,0},{0,1,0,0},{0,0,1,0}}};
    const float origin[]{200000, 50, -320000};
    const float box[]{.3f,.1f,.4f}, zero[3]{}, window[2][2]{{-1,1},{-1,1}};
    Matrix model=identity;
    model.m[0][3]=1.25f;
    CHECK(shadow::overlaps(model,zero,box,window));
    model.m[0][3]=1.31f;
    CHECK(!shadow::overlaps(model,zero,box,window));
    Matrix sun=identity;
    sun.m[0][0]=sun.m[1][1]=1.f/2048;
    const float receiver[3][3]{{0,0,0},{0,20,0},{20,0,0}};
    float previous=1;
    for (int i=0;i<=1024;++i) {
        float focus[]{origin[0]-i,origin[1],origin[2]};
        const auto m=shadow::receiver(sun,identity,origin,focus);
        const float w=split.triangle(m,receiver);
        CHECK(w<=previous && previous-w<.006f);
        CHECK(w==split.nearWeight((i+20)/2048.f));
        previous=w;
        sun.m[0][3]+=1; // snapped translations must not affect the weight
    }
    CHECK(previous==0);
    const float tooWide[3][3]{{-1000,0,0},{10,20,0},{0,0,0}};
    CHECK(split.triangle(shadow::receiver(sun,identity,origin,origin),tooWide)==0);
    const float down[]{0,-1,0};
    float right[3],up[3];
    shadow::stationaryGrid(down,right,up);
    CHECK(right[0]==1 && up[2]==-1);
    auto grid=identity;
    grid.m[0][0]=grid.m[1][1]=1.f/2048;
    for (int i=0;i<2100;++i) {
        grid.m[0][3]=i/2048.f;
        const auto selection=shadow::select(split,grid,receiver,2.5f);
        CHECK(selection.weight>0 && selection.weight<=1);
        if (i==0) CHECK(selection.base==shadow::Map::Near);
        if (i==640) CHECK(selection.base==shadow::Map::Middle && selection.detail==shadow::Map::Near);
        if (i==950) CHECK(selection.base==shadow::Map::Middle && selection.detail==shadow::Map::Middle);
        if (i==1600) CHECK(selection.base==shadow::Map::Far && selection.detail==shadow::Map::Middle);
        if (i==2000) CHECK(selection.base==shadow::Map::Far && selection.detail==shadow::Map::Far);
    }
    float crop[2][2]{{-.5f,.25f},{-.5f,.5f}};
    shadow::includeSubject(crop,{.5f,-.5f},.125f);
    CHECK(crop[0][1]==.625f && crop[1][0]==-.625f);
    const std::uint16_t ids[]{1,2,3,4,5,6,7,8,9,10,11,12};
    const std::uint8_t keys[]{2,255,0,2};
    std::uint16_t packed[9]{};
    unsigned draws=0;
    auto emit=[&](unsigned k,auto span) { draws+=k+unsigned(span.size()); };
    CHECK(!shadow::group<2>(ids,keys,packed,emit));
    CHECK(!shadow::group<3>(ids,keys,std::span(packed).first(8),emit));
    CHECK(draws==0 && shadow::group<3>(ids,keys,packed,emit));
    CHECK(draws==11 && packed[0]==7 && packed[3]==1 && packed[6]==10 && packed[8]==12);

    Surface s{};
    s.pixel=hand::pixels(hand::Opaque,hand::DepthWritten);
    s.pixel.alphaTest=alphaWord(Compare::Greater,127);
    const auto original=s;
    CHECK(!shadow::overlay(s,std::numeric_limits<float>::quiet_NaN()));
    s.marks=Marks::Count;
    CHECK(!shadow::overlay(s,.5f) && s.pixel==original.pixel);
    s.marks=Marks::None;
    s.blendColor = 0x204080ff;
    CHECK(shadow::overlay(s,.5f));
    CHECK(!s.blendColor);
    CHECK(s.blendAlpha==128 && s.pixel.alphaTest==original.pixel.alphaTest);
    CHECK(s.pixel.depth==depthWord(Compare::Equal,original.pixel.depth&(kWriteColor|kWriteAlpha)));
    CHECK(s.pixel.blend==0xd0dc0000u);
    CHECK(!shadow::overlay(s,.25f));
    s=original;
    s.pixel.blend=kNoBlend;
    CHECK(shadow::overlay(s,1) && s.blendAlpha==255 && s.pixel.blend==0xdcdc0000u);

    Image t{};
    t.format=PixelFormat::ETC1;
    t.widthLog2=7; t.heightLog2=9; t.levels=5; t.maxLevel=32;
    CHECK(lastMip(t,false)==4 && lastMip(t,true)==3);
    t.maxLevel=16;
    CHECK(lastMip(t,true)==2);
    t.maxLevel=32;
    t.widthLog2=9;
    CHECK(lastMip(t,true)==4);
    t.widthLog2=7;
    t.format=PixelFormat::RGBA8;
    CHECK(lastMip(t,true)==4);
    return 0;
}
