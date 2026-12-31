#pragma once
#include "citrogx/snes/bitmap.hpp"
#include <array>

inline bool testSnesBitmap() {
    using namespace citrogx::snes;
    std::array<std::uint8_t, 18 * 16> storage{};
    storage.fill(99);
    Bitmap image{storage, 16, 16, 18};
    if (!clearRect(image, {-3, -1, 6, 3}, 4) || storage[0] != 4 || storage[20] != 4 ||
        storage[21] != 99 || storage[36] != 99 || storage[17] != 99) {
        return false;
    }
    if (clearRect({storage, 16, 16, 15}, {0, 0, 3, 2}) ||
        !clearRect(image, {INT32_MIN, INT32_MAX, 12, 24}) || storage[0] != 4) {
        return false;
    }
    constexpr std::uint8_t obj[]{1, 0, 3, 4, 5, 6};
    // Source columns for a 3->5 enlargement: 0,0,1,1,2. Clip off the
    // first column and leave the two transparent samples untouched.
    if (!scaleObject(image, {-1, 0, 5, 2}, obj, 3, 2) || storage[0] != 1 || storage[1] != 4 ||
        storage[2] != 4 || storage[3] != 3 || storage[18] != 4 || storage[19] != 5 ||
        storage[21] != 6) {
        return false;
    }
    if (!scaleObject(image, {0, 0, 3, 2}, obj, 3, 2, true, true, false) || storage[0] != 6 ||
        storage[2] != 4 || storage[18] != 3 || storage[19] != 0 ||
        scaleObject(image, {0, 0, 5, 2}, obj, 4, 2)) {
        return false;
    }
    constexpr std::uint16_t rows[]{0x8000, 0xc000};
    const Glyph text[]{{rows, 2, 3}, {{}, 0, 2}, {rows, 2, 3}};
    TextCursor pen{-1, 3};
    if (!drawStrip(image, text, pen, 1, 7) || pen.x != 2 || pen.next != 1 || storage[54] != 99 ||
        storage[72] != 7 || storage[58] != 99) {
        return false;
    }
    if (!drawStrip(image, text, pen, 5, 7) || pen.x != 7 || pen.next != 3 || storage[58] != 7 ||
        storage[77] != 7 || drawGlyph(image, 0, 0, {rows, 17, 1}, 2)) {
        return false;
    }
    if (wordPercent(2, 3) != 66 || wordPercent(1, 0) != 65535 ||
        !fillBar(image, {0, 0, 16, 1}, 158, 8, 2) || storage[15] != 8 ||
        !fillBar(image, {0, 0, 16, 1}, 25, 8, 2) || storage[3] != 8 || storage[4] != 2 ||
        storage[15] != 2 || storage[16] != 99) {
        return false;
    }

    if (!clearRect(image, {0, 0, 16, 16})) {
        return false;
    }
    constexpr std::array<float, 6> axes{1, 0, 0, 0, 1, 0};
    unsigned visible = 0;
    auto sample = [&](unsigned u, unsigned v, float, float, float z) {
        ++visible;
        return z == 1 ? 255u : u + 2 * v;
    };
    if (drawSphere(image, 0, 0, 0, axes, sample) || !drawSphere(image, 0, 0, 2, axes, sample) ||
        visible != 6 || storage[0] != 255 || storage[2] != 80 || storage[3] != 0 || storage[18] != 16) {
        return false;
    }
    if (!clearRect(image, {0, 0, 16, 16})) {
        return false;
    }
    storage[8] = 0x85;
    storage[8 * 18 + 1] = 2;
    std::array<std::uint8_t, 256> planar{};
    if (!writePlanar(planar, image, 8) || planar[128] != 128 || planar[144] != 128 ||
        planar[177] != 128 || planar[65] != 64) {
        return false;
    }
    if (!writePlanar(planar, image, 4, false) || planar[32] != 128 || planar[48] != 128 ||
        planar[65] != 64 || writePlanar(std::span(planar).first<127>(), image, 4) ||
        writePlanar(planar, image, 3)) {
        return false;
    }
    return writePlanar(planar, image, 2) && planar[32] == 128 && planar[17] == 64;
}
