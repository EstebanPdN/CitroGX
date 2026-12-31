#pragma once
#include <cstdint>

namespace render::device {
// Statistics on an evenly spaced grid in the displayed top framebuffer.
// Sample the actual LCD transfer, including interpolated presentations.
struct PauseSample {
    unsigned tick{},shown{},red{},green{},blue{},violet{},black{};
    static constexpr unsigned points=40*24;
    void read(const std::uint8_t* bgr) {
        for (unsigned x=5;x<400;x+=10) for (unsigned y=5;y<240;y+=10) {
            const auto* pixel=bgr+3*(x*240+y);
            const unsigned r=pixel[2],g=pixel[1],b=pixel[0];
            red+=r; green+=g; blue+=b;
            violet+=r>80 && b>75 && r>g+34 && b>g+26;
            black+=r<9 && g<9 && b<9;
        }
    }
};
bool samplePause(PauseSample& sample);
}
