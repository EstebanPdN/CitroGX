#ifndef CITROGX_DS_EFFECTS_HPP
#define CITROGX_DS_EFFECTS_HPP
// Native PICA200 state changes. One draw binds buffer 0 and only the
// effect registers whose values changed since the preceding draw.
#include "../commands.hpp"
#include <array>
#include <cstdint>
namespace citrogx::ds::effects {
enum Register : std::uint32_t {
    reg_culling = 0x040,
    reg_colour_operation = 0x100,
    reg_blend_function = 0x101,
    reg_alpha_test = 0x104,
    reg_stencil_test = 0x105,
    reg_stencil_operation = 0x106,
    reg_depth_colour_mask = 0x107,
    reg_gas_depth = 0x126,
    reg_buffer0_offset = 0x203
};
constexpr std::uint32_t header(std::uint32_t reg, unsigned mask = 15, unsigned parameters = 1,
                               bool consecutive = false) noexcept {
    return citrogx::commandHead(reg & 0x3ffu, mask & 15u, parameters - 1, consecutive);
}
// libctru GPU_MAKEGASDEPTHFUNC for a GPU_TESTFUNC.
constexpr std::uint32_t gas_depth_function(unsigned test) noexcept {
    return (0xAF02u >> ((test & 7u) << 1)) & 3u;
}
// The writes of one draw, submitted after the variable uniform rows and
// immediately before the indexed draw packet. Always an even word count.
struct Deltas {
    // buffer 4 + culling 2 + depth 4 + stencil 4 + alpha 2 + blend 2 + colour operation 2
    std::array<std::uint32_t, 24> words;
    unsigned count = 0;
    // A failed write invalidates the entire batch. Drop the draw and
    // rebind the state after reset. Never submit a partial effect.
    bool overflow = false;
    bool valid() const noexcept { return !overflow && count <= words.size() && !(count & 1); }
    void reset() noexcept {
        count = 0;
        overflow = false;
    }
    void write(Register reg, std::uint32_t value, unsigned mask = 15) noexcept {
        if (!valid() || count > words.size() - 2) {
            overflow = true;
            return;
        }
        citrogx::Words out(words.data() + count, words.data() + words.size());
        out.one(reg, value, mask);
        count += 2;
    }
    // Registers 0x203..0x205 of vertex buffer 0: offset from the shared base,
    // attribute permutation, permutation high bits | stride | attribute count.
    void buffer0(std::uint32_t offset, std::uint32_t low, std::uint32_t high) noexcept {
        if (!valid() || count > words.size() - 4) {
            overflow = true;
            return;
        }
        citrogx::packets::buffer0(words.data() + count, offset, low, high);
        count += 4;
    }
};
// Use PICA field values from libctru. Call only the setters that changed.
// A null output updates just the state. A custom Effect type may supply
// the same fields with the corresponding native enum and word types.
struct State {
    std::uint32_t cullMode{}, depthTest{}, alphaTest{}, stencilMode{}, stencilOp{}, alphaBlend{},
        fragOpMode{};
};
template <class Effect> void cull(Effect& e, unsigned mode, Deltas* out) noexcept {
    e.cullMode = static_cast<decltype(e.cullMode)>(mode);
    if (out) {
        out->write(reg_culling, mode & 3u);
    }
}
template <class Effect>
void depth_test(Effect& e, bool enable, unsigned function, unsigned writemask, Deltas* out) noexcept {
    e.depthTest = (enable ? 1u : 0u) | ((function & 7u) << 4) | (writemask << 8);
    if (out) {
        out->write(reg_depth_colour_mask, e.depthTest);
        out->write(reg_gas_depth, gas_depth_function((e.depthTest >> 4) & 7u) << 24, 8);
    }
}
template <class Effect>
void alpha_test(Effect& e, bool enable, unsigned function, unsigned reference, Deltas* out) noexcept {
    e.alphaTest = (enable ? 1u : 0u) | ((function & 7u) << 4) | (reference << 8);
    if (out) {
        out->write(reg_alpha_test, e.alphaTest);
    }
}
template <class Effect>
void stencil(Effect& e, bool enable, unsigned function, unsigned reference, unsigned input_mask,
             unsigned write_mask, unsigned stencil_fail, unsigned depth_fail, unsigned pass,
             Deltas* out) noexcept {
    e.stencilMode = (enable ? 1u : 0u) | ((function & 7u) << 4) | (write_mask << 8) |
                    (reference << 16) | (input_mask << 24);
    e.stencilOp = stencil_fail | (depth_fail << 4) | (pass << 8);
    if (out) {
        out->write(reg_stencil_test, e.stencilMode);
        out->write(reg_stencil_operation, e.stencilOp);
    }
}
template <class Effect>
void alpha_blend(Effect& e, unsigned colour_equation, unsigned alpha_equation, unsigned source_colour,
                 unsigned destination_colour, unsigned source_alpha, unsigned destination_alpha,
                 Deltas* out) noexcept {
    e.alphaBlend = colour_equation | (alpha_equation << 8) | (source_colour << 16) |
                   (destination_colour << 20) | (source_alpha << 24) | (destination_alpha << 28);
    // Select blending in the fragment operation word once.
    const std::uint32_t operation = (e.fragOpMode & ~0xFF00u) | 0x0100u;
    const bool changed = operation != e.fragOpMode;
    e.fragOpMode = operation;
    if (out) {
        out->write(reg_blend_function, e.alphaBlend);
        if (changed) {
            out->write(reg_colour_operation, operation, 7);
        }
    }
}
} // namespace citrogx::ds::effects
#endif
