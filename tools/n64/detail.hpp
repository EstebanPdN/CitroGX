// Utilities shared by the host converter translation units.
#ifndef CITROGX_TOOLS_N64_DETAIL_HPP
#define CITROGX_TOOLS_N64_DETAIL_HPP
#include "fast3d.hpp"

namespace fast3d::detail {
constexpr u32 bits(u64 word, unsigned at, unsigned count) {
    return u32(word >> at) & ((1u << count) - 1);
}

template <class T> std::string keyOf(const T& value) {
    return {reinterpret_cast<const char*>(&value), sizeof value};
}
} // namespace fast3d::detail
#endif
