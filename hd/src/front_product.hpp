#pragma once
#include "matrix.hpp"

namespace render {
// Compose one of the many joint palettes. A paired view also needs the
// halfway pose. Keep it in VFP registers instead of writing two temporary
// 3x4 matrices. All three rows advance together to cover VFP latency.
// Both sources have been read when the first word is stored.
template<bool halfway>
inline void frontProduct(Matrix& out,const Matrix& eye,const Matrix& now,const Matrix* before) {
#if defined(__3DS__) && defined(__arm__) && defined(__VFP_FP__) && !defined(__thumb__)
    static_assert(sizeof(Matrix)==48 && alignof(Matrix)>=4);
    // s12..23 = right operand. s24..31 and s8..11 = left operand.
    // When the first two output rows have consumed each column, reuse
    // its input register for the last row. Preserve (x+y)+z and add
    // translations last, as in the GameCube transform operations.
#define WW_POSE_HALF \
    "vldmia %[prev], {s0-s11}\n\t" "vmov s24, %[half]\n\t" \
    "vadd.f32 s12,s12,s0\n\t" "vadd.f32 s13,s13,s1\n\t" "vadd.f32 s14,s14,s2\n\t" "vadd.f32 s15,s15,s3\n\t" \
    "vadd.f32 s16,s16,s4\n\t" "vadd.f32 s17,s17,s5\n\t" "vadd.f32 s18,s18,s6\n\t" "vadd.f32 s19,s19,s7\n\t" \
    "vadd.f32 s20,s20,s8\n\t" "vadd.f32 s21,s21,s9\n\t" "vadd.f32 s22,s22,s10\n\t" "vadd.f32 s23,s23,s11\n\t" \
    "vmul.f32 s12,s12,s24\n\t" "vmul.f32 s13,s13,s24\n\t" "vmul.f32 s14,s14,s24\n\t" "vmul.f32 s15,s15,s24\n\t" \
    "vmul.f32 s16,s16,s24\n\t" "vmul.f32 s17,s17,s24\n\t" "vmul.f32 s18,s18,s24\n\t" "vmul.f32 s19,s19,s24\n\t" \
    "vmul.f32 s20,s20,s24\n\t" "vmul.f32 s21,s21,s24\n\t" "vmul.f32 s22,s22,s24\n\t" "vmul.f32 s23,s23,s24\n\t"
#define WW_COMPOSE_FRONT(average, extra) \
    asm volatile("vldmia %[pose], {s12-s23}\n\t" average \
        "vldmia %[view], {s24-s31}\n\t" "vldmia %[last], {s8-s11}\n\t" \
        "vmul.f32 s0,s24,s12\n\t"  "vmul.f32 s1,s24,s13\n\t"  "vmul.f32 s2,s24,s14\n\t"  "vmul.f32 s3,s24,s15\n\t" \
        "vmul.f32 s4,s28,s12\n\t"  "vmul.f32 s5,s28,s13\n\t"  "vmul.f32 s6,s28,s14\n\t"  "vmul.f32 s7,s28,s15\n\t" \
        "vmul.f32 s12,s8,s12\n\t"  "vmul.f32 s13,s8,s13\n\t"  "vmul.f32 s14,s8,s14\n\t"  "vmul.f32 s15,s8,s15\n\t" \
        "vmla.f32 s0,s25,s16\n\t"  "vmla.f32 s1,s25,s17\n\t"  "vmla.f32 s2,s25,s18\n\t"  "vmla.f32 s3,s25,s19\n\t" \
        "vmla.f32 s4,s29,s16\n\t"  "vmla.f32 s5,s29,s17\n\t"  "vmla.f32 s6,s29,s18\n\t"  "vmla.f32 s7,s29,s19\n\t" \
        "vmla.f32 s12,s9,s16\n\t"  "vmla.f32 s13,s9,s17\n\t"  "vmla.f32 s14,s9,s18\n\t"  "vmla.f32 s15,s9,s19\n\t" \
        "vmla.f32 s0,s26,s20\n\t"  "vmla.f32 s1,s26,s21\n\t"  "vmla.f32 s2,s26,s22\n\t"  "vmla.f32 s3,s26,s23\n\t" \
        "vmla.f32 s4,s30,s20\n\t"  "vmla.f32 s5,s30,s21\n\t"  "vmla.f32 s6,s30,s22\n\t"  "vmla.f32 s7,s30,s23\n\t" \
        "vmla.f32 s12,s10,s20\n\t" "vmla.f32 s13,s10,s21\n\t" "vmla.f32 s14,s10,s22\n\t" "vmla.f32 s15,s10,s23\n\t" \
        "vadd.f32 s3,s3,s27\n\t" "vadd.f32 s7,s7,s31\n\t" "vadd.f32 s15,s15,s11\n\t" \
        "vstmia %[dest], {s0-s7}\n\t" "vstmia %[end], {s12-s15}" \
        : : [pose]"r"(&now), [view]"r"(&eye), [last]"r"(eye.m[2]), [dest]"r"(&out), [end]"r"(out.m[2]) extra \
        : "d0","d1","d2","d3","d4","d5","d6","d7","d8","d9","d10","d11","d12","d13","d14","d15","memory")
#define WW_POSE_INPUTS , [prev]"r"(before), [half]"r"(0x3f000000u)
    if constexpr (halfway) WW_COMPOSE_FRONT(WW_POSE_HALF, WW_POSE_INPUTS);
    else WW_COMPOSE_FRONT("", );
#undef WW_POSE_INPUTS
#undef WW_COMPOSE_FRONT
#undef WW_POSE_HALF
#else
    if constexpr (halfway) out=product(eye,middle(now,*before));
    else out=product(eye,now);
#endif
}
} // namespace render
