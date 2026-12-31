// Native indexed batches for renderers that own their vertex streams.
#ifndef CITROGX_DRAW_HPP
#define CITROGX_DRAW_HPP

#include "commands.hpp"
#include <array>

namespace citrogx::draw {

// Copy the precompiled command words from packets.hpp. Only the destination
// is patched, so two in-flight lists can use the same packet.
namespace detail {
template <bool Strip> consteval auto bindAndDraw() {
    std::array<u32, 32> result{};
    packets::masked<reg::VertexBuffer0>(result.data(), 0);
    const auto& packet = packets::kIndexed[Strip];
    for (unsigned i = 0; i < packet.size(); ++i) {
        result[2 + i] = packet[i];
    }
    return result;
}
} // namespace detail

// Bind stream zero and emit a 16-bit indexed draw as one operation.
// Offsets are bytes relative to VertexBase. The stride, layout and all
// other streams stay live. Rejection leaves the list and cursor untouched.
template <bool Strip = false>
inline bool resident(Words& w, u32 vertexBytes, u32 indexBytes, u32 count) {
    static constexpr auto packet = detail::bindAndDraw<Strip>();
    static_assert(packet[7] == commandHead(reg::IndexBuffer, 15, 0, false));
    static_assert(packet[9] == commandHead(reg::VertexCount, 15, 0, false));
    if ((indexBytes & 1) || count < 3 || !w.room(packet.size())) {
        return false;
    }
    u32* const dst = w.at();
    w.copy(packet.data(), packet.size());
    dst[0] = vertexBytes;
    dst[6] = 0x80000000u | indexBytes;
    dst[8] = count;
    return true;
}

// Order: top left, top right, bottom right, bottom left. Copy into aligned
// GPU-visible memory once and flush the range before first use. The template
// data itself need not live in linear memory. Shift the vertex stream, not
// this index buffer, to start a batch at any vertex in a mixed mesh.
template <unsigned Quads> consteval auto quadIndices() {
    static_assert(Quads > 0 && Quads <= 16384);
    std::array<u16, 6 * Quads> out{};
    for (unsigned i = 0; i < Quads; ++i) {
        const unsigned v = 4 * i, k = 6 * i;
        out[k] = u16(v);
        out[k + 1] = u16(v + 1);
        out[k + 2] = u16(v + 2);
        out[k + 3] = u16(v);
        out[k + 4] = u16(v + 2);
        out[k + 5] = u16(v + 3);
    }
    return out;
}

// Capacity is the number of quads prepared with quadIndices.
template <unsigned Capacity>
inline bool quads(Words& w, u32 vertexBytes, u32 indexBytes, u32 count) {
    static_assert(Capacity > 0 && Capacity <= 16384);
    return count && count <= Capacity && resident(w, vertexBytes, indexBytes, 6 * count);
}

} // namespace citrogx::draw
#endif
