// Native affine transforms. No source commands or fixed point in the render loop.
#ifndef CITROGX_N64_TRANSFORM_HPP
#define CITROGX_N64_TRANSFORM_HPP

#include <citrogx/render.hpp>
#include <array>

namespace citrogx::n64 {
inline constexpr Matrix identity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}};

// The native convention uses column vectors. Append a local transform to the parent.
constexpr Matrix compose(const Matrix& parent, const Matrix& local) {
    Matrix result{};
    for (unsigned i = 0; i < 3; ++i) {
        result.m[i][3] = parent.m[i][3];
        for (unsigned j = 0; j < 4; ++j) {
            for (unsigned k = 0; k < 3; ++k) {
                result.m[i][j] += parent.m[i][k] * local.m[k][j];
            }
        }
    }
    return result;
}

// Pass top() to a pose only after copying it to storage that outlives the draw.
template <unsigned Capacity = 32> class ModelStack {
    static_assert(Capacity > 0);
    std::array<Matrix, Capacity> data_{identity};
    unsigned at_{};

public:
    constexpr const Matrix& top() const { return data_[at_]; }
    constexpr bool push() {
        if (at_ + 1 == Capacity) {
            return false;
        }
        data_[at_ + 1] = top();
        ++at_;
        return true;
    }
    constexpr bool pop(unsigned count = 1) {
        if (!count || count > at_) {
            return false;
        }
        at_ -= count;
        return true;
    }
    constexpr void load(const Matrix& m) { data_[at_] = m; }
    constexpr void multiply(const Matrix& local) { load(compose(top(), local)); }
};

// Convert clip depth [-w,w] to [-w,0]. Keep the native row-major projection.
constexpr void clipDepth(float (&projection)[4][4]) {
    for (unsigned i = 0; i < 4; ++i) {
        projection[2][i] = (projection[2][i] - projection[3][i]) * 0.5f;
    }
}
} // namespace citrogx::n64
#endif
