#pragma once
#include <citrogx/ds/lighting.hpp>
#include <citrogx/ds/vertex.hpp>

inline bool checkDsLighting() {
    namespace dl = citrogx::ds::lighting;
    constexpr dl::Basis identity{4096, 0, 0, 0, 4096, 0, 0, 0, 4096};
    constexpr auto a = dl::transform(identity, {-512, 511, 256}, 0x421f);
    static_assert(dl::validLight(a) && a.direction[0] == 512 && a.direction[1] == -511 &&
                  a.direction[2] == -256 && a.reciprocal == 1024);
    static_assert(a.color[0] == 31 && a.color[1] == 16 && a.color[2] == 16);
    static_assert(dl::validDirection({-512, 0, 511}) && !dl::validDirection({0, 0, 512}));
    static_assert(dl::signed11(1024) == -1024 && dl::signed11(2047) == -1 && dl::signed11(2048) == 0);
    static_assert(dl::specularReciprocal(511) == 262144 && dl::specularReciprocal(512) == 0 &&
                  dl::specularReciprocal(513) == -262144);
    // Wide products and floor division give a reference independent of the
    // implementation's unsigned low words, even for a negative fraction.
    constexpr dl::Basis basis{-1, 2147483647, 4100, 0, -2147483647 - 1, -1, 0, 131073, 16384};
    constexpr dl::Direction d{1, 284, -511};
    const auto b = dl::transform(basis, d, 0x1234);
    for (unsigned row = 0; row < 3; ++row) {
        std::int64_t sum = 0;
        for (unsigned col = 0; col < 3; ++col) {
            sum += std::int64_t(basis[col * 3 + row]) * d[col];
        }
        const auto q = sum / 4096 - (sum % 4096 < 0);
        const int expected = int(std::uint64_t(1024 - q) & 2047) - 1024;
        if (b.direction[row] != expected) {
            return false;
        }
    }
    dl::Rows<12> normal{};
    dl::normalRows<false>(basis, normal);
    if (dl::normalRows(basis, normal)) {
        return false;
    }
    for (unsigned i = 0; i < 9; ++i) {
        unsigned bits = 0;
        for (unsigned digit = 0; digit < 4; ++digit) {
            bits |= unsigned(normal[3 * digit + i % 3][i / 3]) << (6 * digit);
        }
        if (bits != (std::uint32_t(basis[i]) & 0x7fffff)) {
            return false;
        }
    }
    auto equivalent = basis;
    equivalent[0] = 0x7fffff;
    if (dl::normalRows(equivalent, normal)) {
        return false;
    }
    equivalent[0] ^= 0x400000;
    if (!dl::normalRows(equivalent, normal)) {
        return false;
    }

    const dl::Light lights[]{a, b, {{1, 2, 3}, {4, 5, 6}, -128}, {{0, 0, -1}, {1, 2, 3}, 512}};
    dl::Rows<4> directions{}, colors{};
    unsigned seen = 0;
    auto read = [&](unsigned slot) {
        seen |= 1u << slot;
        return lights[slot];
    };
    const auto all = dl::lightRows(15, read, directions, colors);
    if (seen != 15 || all.count != 4 || !all.directions || !all.colors || directions[2][3] != 0 ||
        directions[3][3] != 512 || colors[3][2] != 3) {
        return false;
    }
    seen = 0;
    const auto pair = dl::lightRows(10, read, directions, colors);
    if (seen != 10 || pair.count != 2 || directions[0][0] != b.direction[0] ||
        directions[1][3] != 512 || directions[3] != dl::Row{} || colors[2] != dl::Row{}) {
        return false;
    }
    const auto same = dl::lightRows(10, read, directions, colors);
    if (same.directions || same.colors) {
        return false;
    }
    dl::Rows<32> bank{};
    dl::ShineTable table{};
    for (unsigned i = 0; i < table.size(); ++i) {
        table[i] = std::uint8_t(255 - i);
    }
    if (!dl::shininessRows(table, bank) || dl::shininessRows(table, bank) || bank[0][0] != 255 ||
        bank[1][0] != 251 || bank[31][3] != 128) {
        return false;
    }
    std::array<std::uint16_t, 32> toon{};
    toon[31] = 0x7c1f;
    return dl::colorRows(toon, bank) && bank[31] == dl::Row{31, 0, 31, 0} && !dl::colorRows(toon, bank);
}

inline bool checkDsVertex() {
    namespace dl = citrogx::ds::lighting;
    constexpr dl::Basis identity{4096, 0, 0, 0, 4096, 0, 0, 0, 4096};
    dl::ToonTable toon{};
    dl::ShineTable shine{};
    unsigned seen = 0;
    auto read = [&](unsigned slot) {
        seen |= 1u << slot;
        return dl::transform(identity, {0, 0, -512}, 0x7fff);
    };
    const dl::Material material{31, 0, 0, 0, 4, false, false, false};
    const dl::PreparedVertexLighting shade(identity, material, read, shine, toon);
    using Color = std::array<std::uint8_t, 4>;
    if (seen != 4 || shade.colour({0, 0, 511}) != Color{239, 0, 0, 255} ||
        shade.colour({0, 0, -512}) != Color{0, 0, 0, 255}) {
        return false;
    }
    toon[31] = 0x3e0;
    const dl::PreparedVertexLighting tint(identity, {0, 0, 0, 31, 0, false, true, false}, read, shine,
                                          toon);
    toon.fill(0);
    return seen == 4 && tint.colour({0, 0, 0}) == Color{0, 255, 0, 255};
}
