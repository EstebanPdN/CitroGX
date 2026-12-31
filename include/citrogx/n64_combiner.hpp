// Make the GPU commands of an N64Combiner. The converter and programs with their own materials use it.
#ifndef CITROGX_N64_COMBINER_HPP
#define CITROGX_N64_COMBINER_HPP

#include "citrogx/n64.h"
#include <cstdint>

namespace citrogx::n64 {

// One stage. The words have the form of native::LookStage.
struct CombinerStage {
    std::uint32_t source, operand, function, scale;
    std::uint32_t constant;     // RGBA bytes, red first. For color and alpha of N64_ZERO.
    std::uint8_t color, alpha;  // N64Constant
};

// Use one to six stages.
constexpr N64Combiner combiner(const CombinerStage* stages, unsigned count) {
    constexpr std::uint32_t place[6]{0x0C0, 0x0C8, 0x0D0, 0x0D8, 0x0F0, 0x0F8};
    if (!stages || !count || count > 6) {
        return {};
    }
    N64Combiner c{};
    const auto put = [&](std::uint32_t word) { c.words[c.count++] = word; };
    for (unsigned i = 0; i < 6; ++i) {
        const bool used = i < count;
        const CombinerStage stage = used ? stages[i] : CombinerStage{0x000F000F, 0, 0, 0, 0, 0, 0};
        put(stage.source);
        put(0x80000000u | 4u << 20 | 15u << 16 | place[i]);
        put(stage.operand);
        put(stage.function);
        put(stage.constant);
        put(stage.scale);
        c.color[i] = stage.color, c.alpha[i] = stage.alpha;
    }
    put(0), put(7u << 16 | 0x0E0); // The buffer does not change.
    put(0), put(15u << 16 | 0x0FD);
    c.stages = std::uint8_t(count);
    return c;
}

} // namespace citrogx::n64

#endif // CITROGX_N64_COMBINER_HPP
