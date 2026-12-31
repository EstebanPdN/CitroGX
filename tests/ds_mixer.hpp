#pragma once
#include <citrogx/ds/mixer.hpp>

inline bool checkDsMixer() {
    using namespace citrogx::ds::mixer;
    const std::int16_t extrema[] = {-32768, -3, 1, 32767};
    const unsigned ticks[] = {0, 1, 1, 1, 1, 1, 1};
    Voice one{extrema, 65535, 4, 0, false, 1, 1024, 65535, -2, false};
    Pair sums[7]{};
    std::int32_t l[7]{}, r[7]{};
    l[6] = r[6] = 17;
    if (mixVoice(one, ticks, false, 7, true, sums, l, r) != 6 || !one.ended || one.timer != 65535 ||
        one.pos != 4) {
        return false;
    }
    const std::int32_t left[] = {0, 0, -32, -1, 0, 31, 17};
    const std::int32_t right[] = {0, 0, -32768, -3, 1, 32767, 17};
    for (unsigned i = 0; i < 7; ++i) {
        if (l[i] != left[i] || r[i] != right[i] || sums[i].l != (i == 6 ? 0 : left[i]) ||
            sums[i].r != (i == 6 ? 0 : right[i])) {
            return false;
        }
    }

    // Eight frames cross the boundary three times. Start in the middle
    // of the voice and preserve a nonzero accumulator in each channel.
    std::int16_t data[10];
    for (int i = 0; i < 10; ++i) {
        data[i] = std::int16_t((i - 4) * 1024);
    }
    const unsigned uniform[] = {3, 3, 3, 3, 3, 3, 3, 3};
    const int positions[] = {2, 5, 8, 3, 6, 9, 4, 7};
    Voice loop{data, 65535, 10, 2, true, 1024, -512, 65535, 7, false};
    Pair out[8];
    for (auto& p : out) {
        p = {41, -7};
    }
    if (mixVoice(loop, uniform, true, 8, true, out) != 8 || loop.ended || loop.pos != 7 ||
        loop.timer != 65535) {
        return false;
    }
    for (unsigned i = 0; i < 8; ++i) {
        const int x = data[positions[i]];
        if (out[i].l != 41 + x || out[i].r != -7 - x / 2) {
            return false;
        }
    }
    const unsigned varying[] = {3, 7, 16, 0, 1, 2, 4, 9};
    Pair reference[8]{}, actual[8]{};
    Voice control = loop;
    const auto played = mixPortable(control, varying, 8, true, reference, nullptr, nullptr);
    if (mixVoice(loop, varying, false, 8, true, actual) != played || loop.pos != control.pos ||
        loop.timer != control.timer || loop.ended != control.ended ||
        std::memcmp(reference, actual, sizeof actual) != 0) {
        return false;
    }
    Voice muted{extrema, 65535, 4, 0, false, 1024, 1024, 65535, -2, false};
    Pair untouched[7]{};
    untouched[3] = {1, -1};
    if (mixVoice(muted, ticks, false, 7, false, untouched) != 6 || !muted.ended ||
        untouched[3].l != 1 || untouched[3].r != -1) {
        return false;
    }
    const Pair limits[] = {{INT32_MIN, INT32_MAX}, {-1, 255}, {-257, 256}};
    std::uint8_t bytes[14]{};
    bytes[0] = bytes[13] = 23;
    const std::uint8_t expected[] = {23, 0, 128, 255, 127, 255, 255, 0, 0, 254, 255, 1, 0, 23};
    storeBlock(limits, 3, bytes + 1);
    if (std::memcmp(bytes, expected, sizeof bytes) != 0) {
        return false;
    }
    std::memset(bytes + 1, 0, 12);
    storeBlock(limits, 3, bytes + 1, true);
    return std::memcmp(bytes, expected, sizeof bytes) == 0;
}
