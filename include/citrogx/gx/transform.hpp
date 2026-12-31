// Source-side XF parameters, lighting and display sizing. All matrices
// are row-major. The port controls the lifetime of its shader uniforms.
#pragma once
#include <stdint.h>
#include <math.h>

namespace citrogx::gx::xf {
struct Vector {
    float x, y, z;
};
struct Direction {
    Vector position, normal;
};
struct Spot {
    float a0, a1, a2;
};
struct CopyScale {
    unsigned scale, lines;
};
struct Display {
    uint16_t width, height, lines, left, top, outputWidth, outputHeight;
};

constexpr void normalMatrix(float (&out)[9], const float* matrix) {
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            out[3 * i + j] = matrix[4 * i + j];
        }
    }
}

constexpr void projection(float (&out)[6], const float* m, bool ortho) {
    out[0] = m[0];
    out[1] = m[ortho ? 3 : 2];
    out[2] = m[5];
    out[3] = m[ortho ? 7 : 6];
    out[4] = m[10];
    out[5] = m[11];
}

constexpr float jitter(float top, unsigned field) {
    return field ? top : top - 0.5f;
}
constexpr unsigned currentMatrix(unsigned slot) {
    return slot < 64 ? slot : 0;
}
constexpr unsigned firstLight(unsigned mask) {
    for (unsigned i = 0; i < 8; ++i) {
        if (mask & (1u << i)) {
            return i;
        }
    }
    return 8;
}

constexpr void channel(uint8_t (&out)[2][4], unsigned id, const uint8_t (&value)[4]) {
    if (id >= 6) {
        return;
    }
    if (id < 2 || id >= 4) {
        for (int k = 0; k < 3; ++k) {
            out[id & 1][k] = value[k];
        }
    }
    if (id >= 2) {
        out[id & 1][3] = value[3];
    }
}

constexpr Vector direction(float x, float y, float z) {
    return {-x, -y, -z};
}
inline Direction specular(float x, float y, float z) {
    const float hx = -x, hy = -y, hz = 1.f - z;
    const float length2 = hx * hx + hy * hy + hz * hz;
    const float k = length2 ? 1.f / sqrtf(length2) : 0.f;
    return {{-1048576.f * x, -1048576.f * y, -1048576.f * z}, {hx * k, hy * k, hz * k}};
}
inline Spot spot(float cutoff, unsigned function) {
    if (!function || function > 6 || !(cutoff > 0.f && cutoff <= 90.f)) {
        return {1, 0, 0};
    }
    const float r = float(3.141592653589793 * cutoff) / 180.f;
    const float c = cosf(r), d = 1.f - c;
    if (function == 1) {
        return {-1000.f * c, 1000.f, 0};
    }
    if (d == 0) {
        return {1, 0, 0};
    }
    if (function == 2) {
        return {-c * (1.f / d), 1.f / d, 0};
    }
    if (function == 3) {
        return {0, -c * (1.f / d), 1.f / d};
    }
    const float i = 1.f / (d * d);
    if (function == 4) {
        return {i * (c * (c - 2.f)), 2.f * i, -i};
    }
    if (function == 5) {
        return {(-4.f * i) * c, 4.f * (1.f + c) * i, -4.f * i};
    }
    return {1.f - i * (2.f * c * c), 4.f * c * i, -2.f * i};
}

// Legacy field sizing uses a nine-bit 8.8 reciprocal and a 10-bit line limit.
constexpr CopyScale copyScale(unsigned height, float factor) {
    const float q = factor >= 0x1p-23f ? 256.f / factor : 256.f;
    unsigned scale = unsigned(q) & 511;
    if (!scale) {
        scale = 256;
    }
    height &= 65535;
    if (!height) {
        height = 1;
    }
    unsigned lines = ((height - 1) << 8) / scale + 1;
    if (scale > 128 && scale < 256) {
        unsigned odd = scale;
        while (!(odd & 1)) {
            odd >>= 1;
        }
        if (!(height % odd)) {
            ++lines;
        }
    }
    return {scale, lines > 1024 ? 1024 : lines};
}

// Reject crops that would underflow an output dimension or wrap an origin.
constexpr bool overscan(Display& v, unsigned x, unsigned y, unsigned tv, unsigned mode) {
    if (!v.lines || x > 0x7fff || y > 0x7fff) {
        return false;
    }
    const unsigned dx = 2 * x, dy = 2 * y;
    const unsigned fields = !mode && (tv & 3) == 0 ? y : dy;
    const unsigned output = (tv & 3) == 1 ? 2 * dy : dy;
    if (dx >= v.width || dx >= v.outputWidth || dy >= v.lines || output >= v.outputHeight ||
        v.left + x > 65535 || v.top + y > 65535) {
        return false;
    }
    v.width -= dx;
    v.height -= dy * v.height / v.lines;
    v.lines -= fields;
    v.outputWidth -= dx;
    v.outputHeight -= output;
    v.left += x;
    v.top += y;
    return true;
}
} // namespace citrogx::gx::xf
