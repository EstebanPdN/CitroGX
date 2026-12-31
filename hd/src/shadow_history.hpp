#pragma once
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>
#include <algorithm>
#include <cmath>
#include "matrix.hpp"

namespace render::shadow {
// Repeated plants all use the same local geometry. Cover every possible
// matrix slot, including unused vertices. The light has no perspective.
struct RepeatedBox {
    float center[3]{},extent[3]{};
    bool measure(const unsigned char* vertices,unsigned count,unsigned stride) {
        if (!count || count>8192 || stride<3*sizeof(float)) return false;
        float lo[3]{},hi[3]{};
        for (unsigned i=0;i<count;++i) {
            float v[3];
            std::memcpy(v,vertices+i*stride,sizeof v);
            for (unsigned k=0;k<3;++k) {
                if (!(std::fabs(v[k])<65536.f)) return false;
                if (!i || v[k]<lo[k]) lo[k]=v[k];
                if (!i || v[k]>hi[k]) hi[k]=v[k];
            }
        }
        for (unsigned i=0;i<3;++i) {
            center[i]=(lo[i]+hi[i])*.5f;
            extent[i]=(hi[i]-lo[i])*.5f;
        }
        return true;
    }
};
struct Footprint {
    float lo[2]{1,1},hi[2]{-1,-1};
    bool add(const Matrix& m,const RepeatedBox& box) {
        for (unsigned axis=0;axis<2;++axis) {
            const auto* row=m.m[axis];
            float c=row[3],r=0;
            for (unsigned k=0;k<3;++k) {
                c+=row[k]*box.center[k];
                r+=std::fabs(row[k])*box.extent[k];
            }
            if (!(std::fabs(c)<64 && r<64)) return false;
            lo[axis]=std::min(lo[axis],c-r);
            hi[axis]=std::max(hi[axis],c+r);
        }
        return true;
    }
    // The old footprint must be restored even when a plant vanishes.
    // The extra pixels cover vertex precision and the rasterizer's rim.
    bool crop(const Footprint& previous, unsigned size, std::uint32_t (&from)[2],std::uint32_t (&to)[2]) const {
        for (unsigned axis=0;axis<2;++axis) {
            const float a=std::min(lo[axis],previous.lo[axis]);
            const float b=std::max(hi[axis],previous.hi[axis]);
            const float start=(a+1.f)*(.5f*size)-6.f;
            const float end=(b+1.f)*(.5f*size)+6.f;
            if (start>float(to[axis]) || end<float(from[axis]) || a>b) return false;
            from[axis]=unsigned(std::max(float(from[axis]),start));
            to[axis]=unsigned(std::min(float(to[axis]),end));
        }
        return true;
    }
};

// The current frame owns all poses. Keep just their values and the immutable
// asset identities, never a pointer to be dereferenced in a later frame.
// An incomplete description always forces a normal redraw.
class History {
    static constexpr unsigned limit=16384;
    std::vector<std::uint8_t> bytes_;
    unsigned saved_{}, used_{};
    bool matches_{}, complete_{};
public:
    void reset() { saved_=0; }
    bool matching() const { return matches_ && complete_; }
    void begin() {
        if (bytes_.empty()) bytes_.resize(limit);
        used_=0;
        complete_=true;
        matches_=saved_!=0;
    }
    bool put(const void* data,unsigned size) {
        if (!complete_ || !data || size>limit-used_) return complete_=false;
        std::uint8_t* at=bytes_.data()+used_;
        if (!matches_ || used_+size>saved_ || std::memcmp(at,data,size)) {
            matches_=false;
            std::memcpy(at,data,size);
        }
        used_+=size;
        return true;
    }
    template<class T>
    bool put(const T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        return put(&value,sizeof value);
    }
    bool finish() {
        const bool identical=matches_ && complete_ && saved_==used_;
        saved_=complete_ ? used_ : 0;
        return identical;
    }
};
}
