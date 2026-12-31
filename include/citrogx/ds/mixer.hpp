// Native signed PCM mixing for DS ports. Based on EstebanPdN's ARM11 mixer.
// The source player (sseqplayer, WTFPL v2) remains separate.
#ifndef CITROGX_DS_MIXER_HPP
#define CITROGX_DS_MIXER_HPP

#include <cstdint>
#include <cstring>

#if defined(__arm__) && defined(__ARM_FEATURE_DSP) && defined(__ARM_FEATURE_SIMD32) &&                 \
    !defined(__thumb__) && !defined(__ARMEB__) && !defined(CITROGX_DS_MIXER_PORTABLE)
#include <arm_acle.h>
#define CITROGX_DS_MIXER_ARM11 1
#else
#define CITROGX_DS_MIXER_ARM11 0
#endif

namespace citrogx::ds::mixer {

// Each pair is an aligned LDRD/STRD operand on the ARM11.
struct alignas(8) Pair {
    std::int32_t l, r;
};

struct Voice {
    const std::int16_t* data;
    std::uint32_t reload, total, loop;
    bool repeat;
    std::int32_t gl, gr; // Signed gains, magnitude at most 2^18.
    std::uint32_t timer;
    std::int32_t pos; // A negative position is a start delay.
    bool ended;
};

namespace detail {
// Explicit floor division also handles negative values on C++17 targets
// where the result of a signed right shift is implementation-defined.
inline std::int32_t gain(std::int32_t sample, std::int32_t level) noexcept {
    const auto product = std::int64_t(sample) * level;
    return std::int32_t(product < 0 ? -1 - ((-1 - product) >> 10) : product >> 10);
}

inline std::int32_t signedWord(std::uint32_t bits) noexcept {
    std::int32_t value;
    std::memcpy(&value, &bits, sizeof value);
    return value;
}

// Advance before sampling. One output frame can cross several source
// positions. A one-shot ends on the first crossing beyond the data.
inline bool advance(Voice& voice, unsigned ticks) noexcept {
    voice.timer += ticks;
    while (voice.timer >= 65536) {
        voice.timer -= 65536 - voice.reload;
        if (++voice.pos >= std::int32_t(voice.total)) {
            if (!voice.repeat) {
                voice.ended = true;
                return false;
            }
            voice.pos = signedWord(voice.loop);
        }
    }
    return true;
}
} // namespace detail

inline unsigned mixPortable(Voice& voice, const unsigned* ticks, unsigned count, bool audible,
                            Pair* mix, std::int32_t* left, std::int32_t* right) noexcept {
    voice.ended = false;
    for (unsigned i = 0; i < count; ++i) {
        if (!detail::advance(voice, ticks[i])) {
            return i;
        }
        if (!audible) {
            continue;
        }
        const auto sample = voice.pos < 0 ? 0 : voice.data[voice.pos];
        const auto l = detail::gain(sample, voice.gl);
        const auto r = detail::gain(sample, voice.gr);
        if (left) {
            left[i] = l;
            right[i] = r;
        }
        if (mix) {
            mix[i].l = detail::signedWord(std::uint32_t(mix[i].l) + std::uint32_t(l));
            mix[i].r = detail::signedWord(std::uint32_t(mix[i].r) + std::uint32_t(r));
        }
    }
    return count;
}

#if CITROGX_DS_MIXER_ARM11
namespace detail {
// Keep the repeated accumulator loop out of the caller. With the gain
// scaled by 64, SMLAWB shifts the signed product by exactly ten bits.
template <bool Uniform>
__attribute__((noinline)) unsigned mixArm11(Voice& voice, const unsigned* ticks, unsigned count,
                                            Pair* mix) noexcept {
    voice.ended = false;
    unsigned i = 0;
    for (; i < count; ++i) {
        if (!advance(voice, ticks[Uniform ? 0 : i])) {
            return i;
        }
        if (voice.pos >= 0) {
            break;
        }
    }
    if (i == count) {
        return count;
    }
    const auto gl = voice.gl * 64;
    const auto gr = voice.gr * 64;
    if (!Uniform) {
        // The first non-silent frame already consumed its timer tick.
        do {
            const std::int32_t sample = voice.data[voice.pos];
            Pair pair = mix[i];
            pair.l = __smlawb(gl, sample, pair.l);
            pair.r = __smlawb(gr, sample, pair.r);
            mix[i] = pair;
        } while (++i < count && advance(voice, ticks[i]));
        return i;
    }

    // Bias the 16-bit timer by -65536 so ADDS also selects the next
    // source frame. The two words at restart are loaded only on a wrap.
    const struct {
        const std::int16_t* first;
        unsigned length;
    } restart{voice.repeat ? voice.data + voice.loop : nullptr, voice.total - voice.loop};
    static_assert(sizeof(restart) == 8 && sizeof(Pair) == 8, "ARM11 stereo layout");
    const auto* source = voice.data + voice.pos;
    auto* out = mix + i;
    const auto* stop = mix + count;
    auto remaining = voice.total - unsigned(voice.pos);
    auto timer = voice.timer - 65536u;
    register std::int32_t l asm("r4");
    register std::int32_t r asm("r5");
    std::int32_t sample;
    __asm__ volatile("1: ldrsh %[s], [%[src]]\n"
                     "ldrd %[l], %[r], [%[out]]\n"
                     "smlawb %[l], %[gl], %[s], %[l]\n"
                     "smlawb %[r], %[gr], %[s], %[r]\n"
                     "strd %[l], %[r], [%[out]], #8\n"
                     "cmp %[out], %[stop]\n"
                     "beq 4f\n"
                     "adds %[t], %[t], %[step]\n"
                     "bmi 1b\n"
                     "2: add %[src], %[src], #2\n"
                     "subs %[n], %[n], #1\n"
                     "beq 3f\n"
                     "adds %[t], %[t], %[delta]\n"
                     "bpl 2b\n"
                     "b 1b\n"
                     "3: add %[t], %[t], %[delta]\n"
                     "ldr %[src], [%[loop]]\n"
                     "cmp %[src], #0\n"
                     "beq 4f\n"
                     "ldr %[n], [%[loop], #4]\n"
                     "cmp %[t], #0\n"
                     "bpl 2b\n"
                     "b 1b\n"
                     "4:\n"
                     : [out] "+&r"(out), [src] "+&r"(source), [n] "+&r"(remaining), [t] "+&r"(timer),
                       [l] "=&r"(l), [r] "=&r"(r), [s] "=&r"(sample)
                     : [stop] "r"(stop), [step] "r"(ticks[0]), [delta] "r"(voice.reload - 65536u),
                       [gl] "r"(gl), [gr] "r"(gr), [loop] "r"(&restart)
                     : "cc", "memory");
    voice.timer = timer + 65536u;
    voice.pos = std::int32_t(voice.total - remaining);
    voice.ended = out != stop;
    return unsigned(out - mix);
}
} // namespace detail
#endif

// Supply one tick count per output frame. Set uniform only when they all
// agree. The timer reload is 16-bit. Supply a valid voice with total in
// [1, INT32_MAX], pos < total, and a loop start inside the data if repeating.
// Null mix excludes this voice. Pass both direct buffers or neither.
// Returns the number of elapsed output frames, including the start delay.
inline unsigned mixVoice(Voice& voice, const unsigned* ticks, bool uniform, unsigned count,
                         bool audible, Pair* mix, std::int32_t* left = nullptr,
                         std::int32_t* right = nullptr, bool portable = false) noexcept {
#if CITROGX_DS_MIXER_ARM11
    if (!portable && count && audible && mix && !left && voice.loop <= INT32_MAX &&
        (!voice.repeat || (voice.loop < voice.total && voice.total - voice.loop >= 8))) {
        if (!uniform) {
            return detail::mixArm11<false>(voice, ticks, count, mix);
        }
        if (ticks[0] <= INT32_MAX) {
            return detail::mixArm11<true>(voice, ticks, count, mix);
        }
    }
#else
    (void)uniform;
    (void)portable;
#endif
    return mixPortable(voice, ticks, count, audible, mix, left, right);
}

inline std::int32_t capture(std::int32_t sum, bool portable = false) noexcept {
#if CITROGX_DS_MIXER_ARM11
    if (!portable) {
        return __ssat(sum >> 8, 16);
    }
#else
    (void)portable;
#endif
    const auto value = sum < 0 ? -1 - ((-1 - sum) >> 8) : sum >> 8;
    return value < -32768 ? -32768 : value > 32767 ? 32767 : value;
}

// The caller has already saturated the two signed values.
inline std::uint32_t pack(std::int32_t left, std::int32_t right) noexcept {
#if CITROGX_DS_MIXER_ARM11
    std::uint32_t pair;
    __asm__("pkhbt %0, %1, %2, lsl #16" : "=r"(pair) : "r"(left), "r"(right));
    return pair;
#else
    return std::uint16_t(left) | (std::uint32_t(right) << 16);
#endif
}

// Write little-endian signed 16-bit stereo frames. No alignment requirement.
inline void storeBlock(const Pair* mix, unsigned count, std::uint8_t* output,
                       bool portable = false) noexcept {
#if CITROGX_DS_MIXER_ARM11
    if (!portable) {
        for (unsigned i = 0; i < count; ++i) {
            const auto pair = pack(capture(mix[i].l), capture(mix[i].r));
            std::memcpy(output + i * 4, &pair, 4);
        }
        return;
    }
#else
    (void)portable;
#endif
    for (unsigned i = 0; i < count; ++i) {
        const auto l = std::uint16_t(capture(mix[i].l, true));
        const auto r = std::uint16_t(capture(mix[i].r, true));
        output[4 * i] = std::uint8_t(l);
        output[4 * i + 1] = std::uint8_t(l >> 8);
        output[4 * i + 2] = std::uint8_t(r);
        output[4 * i + 3] = std::uint8_t(r >> 8);
    }
}

} // namespace citrogx::ds::mixer
#endif
