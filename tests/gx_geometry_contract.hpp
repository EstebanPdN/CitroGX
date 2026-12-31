#pragma once
#include <citrogx/gx/geometry.hpp>
#include <array>
#include <cstring>

namespace citrogx::test {
inline bool gxGeometryContract() {
    namespace geo = citrogx::gx::geometry;
    using P = geo::Primitive;
    using I = geo::Index;

    static_assert(geo::indexCount(P::Triangles, 6) == 6);
    static_assert(!geo::indexCount(P::Triangles, 5));
    static_assert(!geo::indexCount(P::Lines, 3));
    static_assert(!geo::indexCount(P::TriangleFan, 2));
    static_assert(!geo::indexCount(P::Points, 0));
    static_assert(geo::indexCount(P::Points, 65536) == 65536);
    static_assert(!geo::indexCount(P::Points, 65537));
    static_assert(geo::indexCount(P::Quads, 65536) == 98304);
    static_assert(!geo::indexCount(P::Quads, 7));
    static_assert(geo::indexCount(P::TriangleStrip, 65536) == 196602);

    const auto check = [](P p, unsigned vertices, unsigned base, const auto& expected) {
        std::array<std::uint16_t, 16> out{};
        return geo::indexCount(p, vertices) == expected.size() &&
               geo::writeIndices(p, vertices, base, out.data(), expected.size()) &&
               !std::memcmp(out.data(), expected.data(), expected.size() * sizeof(out[0]));
    };
    using Six = std::array<std::uint16_t, 6>;
    if (!check(P::TriangleStrip, 4, 1, Six{1, 2, 3, 3, 2, 4}) ||
        !check(P::TriangleFan, 4, 1, Six{1, 2, 3, 1, 3, 4}) ||
        !check(P::Quads, 4, 65532, Six{65532, 65533, 65534, 65532, 65534, 65535}) ||
        !check(P::LineStrip, 4, 3, Six{3, 4, 4, 5, 5, 6}) ||
        !check(P::Lines, 6, 0, Six{0, 1, 2, 3, 4, 5}) ||
        !check(P::Points, 6, 0, Six{0, 1, 2, 3, 4, 5})) {
        return false;
    }
    Six guard{9, 9, 9, 9, 9, 9};
    const auto original = guard;
    if (geo::writeIndices(P::Quads, 4, 65533, guard.data(), 6) ||
        geo::writeIndices(P::Quads, 4, 0, guard.data(), 5) ||
        geo::writeIndices(P::Quads, 4, 0, nullptr, 6) ||
        geo::writeIndices(static_cast<P>(999), 4, 0, guard.data(), 6) || guard != original) {
        return false;
    }

    // Unaligned interleaved records. Strip parity resets after the odd run.
    // A one-vertex strip advances the base without producing a triangle.
    std::array<std::uint8_t, 97> scratch{};
    auto* data = scratch.data() + 1;
    geo::BlockWriter writer;
    writer.reset(data, 96);
    unsigned vertex = 0;
    for (unsigned n : {3u, 4u, 1u, 5u}) {
        if (!writer.begin(P::TriangleStrip, n)) {
            return false;
        }
        auto* dst = writer.reserve(n * 3);
        if (!dst) {
            return false;
        }
        for (unsigned i = 0; i < n; ++i, ++vertex) {
            dst[i * 3] = std::uint8_t(vertex);
            const auto ix = std::uint16_t(vertex + 300);
            std::memcpy(dst + i * 3 + 1, &ix, 2);
        }
    }
    const auto used = writer.finish();
    if (used != 64 || writer.finish()) {
        return false;
    }
    std::array<std::uint8_t, 64> copy{};
    std::memcpy(copy.data(), data, used);
    std::memset(data, 0, 96);
    const auto block = geo::Block::open(copy.data(), used, 3);
    if (!block || block.strips() != 4 || block.vertices() != 13 || block.indices() != 18) {
        return false;
    }
    std::array<std::uint16_t, 18> out{};
    const auto untouched = out;
    if (block.write(23, out.data(), 17) || block.write(65524, out.data(), 18) ||
        block.write(23, nullptr, 18) || out != untouched) {
        return false;
    }
    const std::array<std::uint16_t, 18> want{23, 24, 25, 26, 27, 28, 28, 27, 29,
                                             31, 32, 33, 33, 32, 34, 33, 34, 35};
    if (!block.write(23, out.data(), out.size()) || out != want) {
        return false;
    }

    // Each column has its own index size and source stride. Include the last
    // element, even when source stride is zero. Do not count trailing padding.
    std::size_t extent = 0;
    constexpr auto max = std::numeric_limits<std::size_t>::max();
    const std::uint8_t big[] = {0, 1, 0, 2, 1, 1};
    if (!geo::sourceExtent(copy.data(), 39, 13, 3, 0, I::U8, 8, 6, extent) || extent != 102 ||
        !geo::sourceExtent(copy.data(), 39, 13, 3, 1, I::U16, 8, 6, extent) || extent != 2502 ||
        !geo::sourceExtent(big, 6, 3, 2, 0, I::BigEndianU16, 4, 4, extent) || extent != 1032 ||
        !geo::sourceExtent(big, 6, 3, 2, 0, I::BigEndianU16, 0, 4, extent) || extent != 4 ||
        geo::sourceExtent(big, 5, 3, 2, 0, I::BigEndianU16, 4, 4, extent) ||
        geo::sourceExtent(big, 6, 3, 2, 1, I::U16, 4, 4, extent) ||
        geo::sourceExtent(big, 6, 3, 2, 0, I::BigEndianU16, max, 4, extent) ||
        geo::sourceExtent(big, 6, 3, 0, 0, I::U8, 0, 1, extent) || extent != 4) {
        return false;
    }

    const auto open = [&](std::size_t bytes, std::size_t stride) {
        return geo::Block::open(copy.data(), bytes, stride);
    };
    if (open(63, 3) || open(64, 0) || open(64, 5) || open(64, max) ||
        geo::Block::open(nullptr, 64, 3)) {
        return false;
    }
    // Invalid length, inconsistent total and too many strip entries.
    const std::uint16_t two = 2, zero = 0, large = 65535;
    std::memcpy(copy.data() + 58, &two, 2);
    if (open(64, 3)) {
        return false;
    }
    std::memcpy(copy.data() + 58, &zero, 2);
    if (open(64, 3)) {
        return false;
    }
    std::memcpy(copy.data() + 62, &large, 2);
    if (open(64, 3)) {
        return false;
    }

    writer.reset(data, 32);
    if (!writer.begin(P::Triangles, 6) || !writer.reserve(12) || writer.finish() != 32) {
        return false;
    }
    const auto triangles = geo::Block::open(data, 32, 2);
    if (!triangles || triangles.strips() || triangles.indices() != 6 ||
        !triangles.write(0, guard.data(), 6) || guard != Six{0, 1, 2, 3, 4, 5}) {
        return false;
    }
    writer.reset(data, 32);
    if (!writer.begin(P::Triangles, 3) || writer.begin(P::TriangleStrip, 3) || writer.finish()) {
        return false;
    }
    writer.reset(data, 32);
    if (!writer.begin(P::TriangleStrip, 65535) || writer.begin(P::TriangleStrip, 1)) {
        return false;
    }
    writer.reset(data, 32);
    if (!writer.begin(P::TriangleStrip, 3) || writer.reserve(max) || writer.finish()) {
        return false;
    }
    writer.reset(data, 32);
    if (!writer.begin(P::Triangles, 3) || !writer.reserve(8) || writer.finish()) {
        return false;
    }
    writer.reset(data, 31);
    return !writer.begin(P::Triangles, 3) && !writer.finish();
}
} // namespace citrogx::test
