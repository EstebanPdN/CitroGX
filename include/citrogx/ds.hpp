// Native material constants and W-buffer fog for Nintendo DS source ports.
#ifndef CITROGX_DS_HPP
#define CITROGX_DS_HPP

#include <array>
#include <cmath>
#include <cstdint>

namespace citrogx::ds {

// Combiner constant for INTERPOLATE(constant, previous, constant.a).
// A negative level darkens toward black. A positive one moves toward white.
constexpr std::uint32_t brightness(int level) noexcept {
    const int step = level < -16 ? -16 : level > 16 ? 16 : level;
    const unsigned magnitude = unsigned(step < 0 ? -step : step);
    const unsigned weight = (255 * magnitude + 8) / 16;
    return (weight << 24) | (step > 0 ? 0xffffffu : 0u);
}

// Expand BGR555 to the PICA fog register, with red in bits 0..7.
constexpr std::uint32_t fogColor(std::uint32_t bgr555) noexcept {
    const auto rgb = (bgr555 & 31u) | ((bgr555 & 0x3e0u) << 3) | ((bgr555 & 0x7c00u) << 6);
    return (rgb << 3) | ((rgb >> 2) & 0x070707u);
}

// Given clip Z = a*W + b and window depth p = -Z/W, recover unsigned
// W with 12 fractional bits. Saturate the last four codes at the far edge.
inline std::uint32_t wDepth(float a, float b, float p) noexcept {
    constexpr std::uint32_t farCode = 0xffffffu;
    if (p + a == 0) {
        return farCode;
    }
    const float code = (-b * 4096.f) / (p + a);
    return code >= 0 && code < 16777212.f ? std::uint32_t(code) : farCode;
}

struct FogRamp {
    // Borrow 32 entries from FOG_TABLE. Keep them alive for the life of this view.
    const std::array<std::uint8_t, 32>& entries;
    unsigned offset;
    unsigned shift;

    // Density in units of 1/128. The 32-bit shifter wraps at large shifts.
    constexpr unsigned density(std::uint32_t depth) const noexcept {
        const std::uint32_t base = (offset & 32767u) << 9;
        const auto distance = depth > base ? depth - base : 0u;
        const std::uint32_t position = (distance >> 2) << (shift & 15);
        const unsigned boundary = position >> 17;
        unsigned result = 0;
        if (boundary == 0 || boundary >= entries.size()) {
            result = entries[boundary ? 31 : 0] & 127;
        } else {
            constexpr unsigned unit = 1u << 17;
            const unsigned fraction = position & (unit - 1);
            const unsigned lo = entries[boundary - 1] & 127;
            const unsigned hi = entries[boundary] & 127;
            result = ((unit - fraction) * lo + fraction * hi) / unit;
        }
        return result == 127 ? 128 : result;
    }

    float visibility(float a, float b, float p) const noexcept {
        return float(128 - density(wDepth(a, b, p))) / 128.f;
    }

    // Write 128 initial visibilities followed by their 128 changes. Rebuild
    // only when the projection or ramp changes. The optional error is the
    // largest absolute difference at a sample, in units of visibility.
    void lookup(float a, float b, float* output, float* maxError = nullptr) const noexcept {
        auto sample = [&](unsigned i) { return density(wDepth(a, b, float(i) / 4096.f)); };
        auto unit = [](float x) { return x <= 0 ? 0.f : x >= 1 ? 1.f : x; };
        unsigned last = sample(0);
        float error = 0;
        for (unsigned i = 0; i < 128; ++i) {
            // Fit 33 equally spaced samples at k/32. Centering k at 16
            // allows integer sums, with sum((k-16)^2) = 2992. Adjacent
            // intervals share one sample. Visibility is 1 - density/128.
            unsigned sum = last;
            int moment = 16 * int(last);
            std::uint8_t values[33];
            if (maxError) {
                values[0] = std::uint8_t(last);
            }
            for (unsigned k = 1; k <= 32; ++k) {
                last = sample(i * 32 + k);
                sum += last;
                moment += (16 - int(k)) * int(last);
                if (maxError) {
                    values[k] = std::uint8_t(last);
                }
            }
            const float slope = float(moment) / (2992.f * 128 / 32);
            const float start = (33.f - float(sum) / 128.f - 16.5f * slope) / 33.f;
            const float base = unit(start);
            const float change = unit(start + slope) - base;
            output[i] = base;
            output[i + 128] = change;
            if (maxError) {
                for (unsigned k = 0; k <= 32; ++k) {
                    const float fit = base + change * (float(k) / 32);
                    const float diff = std::fabs(fit - (1.f - float(values[k]) / 128));
                    if (error < diff) {
                        error = diff;
                    }
                }
            }
        }
        if (maxError) {
            *maxError = error;
        }
    }
};

} // namespace citrogx::ds
#endif
