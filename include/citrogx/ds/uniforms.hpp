// Native PICA200 uniform data for callers with linked shader entries.
#ifndef CITROGX_DS_UNIFORMS_HPP
#define CITROGX_DS_UNIFORMS_HPP
#include "../commands.hpp"
namespace citrogx::ds {

struct Vec {
    float w, z, y, x;
};
static_assert(sizeof(Vec) == 16);
constexpr Vec vector(float x, float y, float z, float w) noexcept {
    return {w, z, y, x};
}

// One writer per vertex program bank. Float rows use the hardware order.
// After switching to a shader that aliases these rows, replace the affected
// values. A new instance publishes zero for all boolean uniforms.
class Uniforms {
public:
    Vec* range(unsigned first, unsigned count) noexcept {
        if (first >= 96 || count == 0 || count > 96 - first) {
            return nullptr;
        }
        for (unsigned i = first; i < first + count; ++i) {
            dirty_[i / 32] |= 1u << (i % 32);
        }
        return rows_ + first;
    }
    bool set(unsigned i, float x, float y, float z, float w) noexcept {
        if (auto* out = range(i, 1)) {
            *out = vector(x, y, z, w);
            return true;
        }
        return false;
    }
    // Linked boolean locations 104..119 correspond to b0..b15.
    bool boolean(unsigned id, bool enabled) noexcept {
        if (id < 104 || id >= 120) {
            return false;
        }
        const u32 bit = 1u << (id - 104);
        const u32 next = enabled ? (bits_ | bit) : (bits_ & ~bit);
        bitsDirty_ |= bits_ != next;
        bits_ = next;
        return true;
    }
    // Linked integer locations 96..99 correspond to i0..i3.
    bool integer(unsigned id, unsigned x, unsigned y, unsigned z, unsigned w) noexcept {
        if (id < 96 || id >= 100 || (x | y | z | w) > 255) {
            return false;
        }
        integers_[id - 96] = x | (y << 8) | (z << 16) | (w << 24);
        intMask_ |= 1u << (id - 96);
        return true;
    }
    // Send each consecutive run once. On a short list retain every pending
    // change for a retry. This operation never submits the list.
    bool emit(Words& out) noexcept;

private:
    Vec rows_[96]{};
    u32 dirty_[3]{};
    u32 integers_[4]{};
    u32 intMask_ = 0, bits_ = 0;
    bool bitsDirty_ = true;
    std::size_t required() const noexcept;
};
} // namespace citrogx::ds
#endif
