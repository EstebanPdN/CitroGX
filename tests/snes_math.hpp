#pragma once

#include <citrogx/snes/math.hpp>

inline bool testSnesMath() {
    using namespace citrogx::snes;
    if (wrap16(0xffff) != -1 || add16(32767, 1) != -32768 || subtract16(-32768, 1) != 32767 ||
        asr32(-5, 1) != -3 || asr32(-9, 50) != -1 || asr32(9, 32) != 0 || div2(-1) != 0 ||
        div2(-3) != -2 || mulQ15(-32768, -32768) != -32768 || mulQ15(-1, 16384) != -1) {
        return false;
    }

    std::array<std::int16_t, 256> wave{};
    wave[255] = 17;
    wave[0] = -16;
    wave[1] = 16;
    if (sampleQ15(wave, 0xff80) != 0 || sampleQ15(wave, 0x0040) != -8) {
        return false;
    }

    std::array<std::uint16_t, 256> octant{};
    octant[128] = 1234;
    if (heading(octant, 1, 2) != 1234 || heading(octant, -1, 2) != 65536 - 1234 ||
        heading(octant, -1, -2) != 32768 + 1234 || heading(octant, 2, -1) != 16384 + 1234 ||
        heading(octant, -32768, -32768) != 40960 || heading(octant, 0, 0) != 16384) {
        return false;
    }
    wave.fill(0);
    wave[64] = 32767;
    if (rotationZXY(wave, 0, 0, 0) != MatrixQ15{32766, 0, 0, 0, 32766, 0, 0, 0, 32766} ||
        rotationZXY(wave, 0, 0, 16384) != MatrixQ15{0, -32766, 0, 32766, 0, 0, 0, 0, 32766}) {
        return false;
    }
    DustSequence particles{1};
    if (particles.next() != 131 || particles.carry) {
        return false;
    }
    particles = {65535, true};
    if (particles.next() != 65535 || !particles.carry) {
        return false;
    }

    // Two half products give zero because each one loses the fractional bit.
    const MatrixQ15 m{16384, 0, -32768, 16384, 32767, 16384, 0, 16384, 0};
    if (transformQ15({1, 1, -1}, m) != WordPoint{0, -1, -1}) {
        return false;
    }
    const MatrixQ15 a{-32768, 0, 0, 0, 16384, 0, -32768, -32768, 0};
    const MatrixQ15 b{-32768, 32767, 0, 0, 32767, 0, 0, 0, 0};
    if (composeQ15(a, b) != MatrixQ15{-32768, -32767, 0, 0, 16383, 0, -32768, 2, 0} ||
        composeQ15(a, b, Q15Overflow::Saturate) !=
            MatrixQ15{32767, -32767, 0, 0, 16383, 0, 32767, -32768, 0}) {
        return false;
    }

    WordPoint u{-4, -8, -4}, v{8, 10, 4};
    if (!clipNear(u, v) || u != WordPoint{2, 1, 0} || v != WordPoint{8, 10, 4}) {
        return false;
    }
    u = {1, 2, -32768};
    v = {2, 1, 0};
    if (!clipNear(v, u) || u.z != 0 || v != WordPoint{2, 1, 0}) {
        return false;
    }
    u = {0, 0, -1};
    v = {1, 1, -9};
    if (clipNear(u, v)) {
        return false;
    }

    // Use direct division as an independent reference for the reciprocal.
    // Include both sides of the clamp and center addition across the signed seam.
    constexpr std::int16_t values[]{-32768, -511, -64, -1, 0, 1, 63, 64, 127, 128, 511, 32767};
    for (int x : values) {
        for (int y : values) {
            for (int z : values) {
                const int ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
                const int divisor = z == 0 ? 1 : z;
                const int peak = ax > ay ? ax : ay;
                const int quotient = peak * 256 / divisor;
                const auto reference = [&](int component, int center) {
                    if (quotient >= 16384 || quotient <= -16384) {
                        return wrap16(center + component * (divisor < 0 ? -16383 : 16383) / peak);
                    }
                    return wrap16(center + component * 256 / divisor);
                };
                const WordPoint camera{wrap16(x), wrap16(y), wrap16(z)};
                const WordPoint pixel{reference(x, 32760), reference(y, -32760), camera.z};
                if (projectWord(camera, 32760, -32760) != pixel) {
                    return false;
                }
            }
        }
    }
    if (!facesViewer({32767, 0, 2}, {-32768, 0, 3}, {32767, -1, 4}) ||
        facesViewer({32767, 0, 2}, {-32768, 0, -3}, {32767, -1, 4})) {
        return false;
    }

    u = {-4, 1, 9};
    v = {8, 7, 12};
    if (!clipScreen(u, v, 7, 10) || u != WordPoint{0, 3, 9} || v != WordPoint{7, 6, 12}) {
        return false;
    }
    const auto saved = u;
    if (clipScreen(u, v, 7, 3) || u != saved || v != WordPoint{7, 6, 12}) {
        return false;
    }
    if (inwardShift(8, 256) != 0 || inwardShift(5, 512) != 3 || inwardShift(-5, 512) != -3 ||
        inwardShift(4, 1024) != 3) {
        return false;
    }
    return edgeStep8_8(1, 1) == 255 && edgeStep8_8(-1, 1) == -256 && edgeStep8_8(2, 3) == 170 &&
           edgeStep8_8(-2, 3) == -171 && edgeStep8_8(100, 0) == 0 && advanceEdge8_8(0, -2048) == 0 &&
           advanceEdge8_8(0, -2049) == -2049 && advanceEdge8_8(32767, 1) == -32768;
}
