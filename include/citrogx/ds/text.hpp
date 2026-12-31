// Sparse 4-bit text planes. Read the current tile data, including edits,
// without rasterizing a framebuffer or issuing a draw for every glyph.
#ifndef CITROGX_DS_TEXT_HPP
#define CITROGX_DS_TEXT_HPP
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace citrogx::ds {
struct TextPlane {
    const std::uint16_t* cells; // 32 columns per row
    unsigned rows;
    const std::uint8_t* tiles; // 32 bytes per 8 x 8 tile
    unsigned tileCount;
    int scrollX, scrollY;
};
// Output in logical pixels. The palette index includes its bank. The caller
// clips to the 256 x 192 viewport and publishes the batch ONLY on success.
// Index zero is transparent within each bank. Rows outside the map are empty.
// The callback returns false to abort, for example when the batch is full.
template <class Emit> inline bool textRectangles(const TextPlane& p, Emit emit) noexcept {
    if (!p.cells || !p.tiles || !p.rows || p.rows > 32 || !p.tileCount || p.tileCount > 1024) {
        return false;
    }
    const unsigned sx = unsigned(p.scrollX) & 255, sy = unsigned(p.scrollY) & 255;
    for (unsigned row = 0; row < p.rows; ++row) {
        const int y = int((8 * row - sy + 7) & 255) - 7;
        if (y >= 192) {
            continue;
        }
        for (unsigned col = 0; col < 32; ++col) {
            const unsigned cell = p.cells[row * 32 + col], index = cell & 1023;
            if (index >= p.tileCount) {
                return false;
            }
            const auto* tile = p.tiles + index * 32;
            std::uint32_t data[8];
            std::memcpy(data, tile, 32);
            unsigned combined = 0;
            for (auto n : data) {
                combined |= n;
            }
            if (!combined) {
                continue;
            }
            const unsigned bank = (cell >> 12) * 16;
            const int x = int((8 * col - sx + 7) & 255) - 7;
            auto rectangle = [&](int dx, int dy, int w, int h, unsigned ink) {
                if (y + dy + h <= 0 || y + dy >= 192) {
                    return true;
                }
                if (x + dx + w > 0 && !emit(x + dx, y + dy, w, h, bank + ink)) {
                    return false;
                }
                return x + dx >= 0 || emit(x + 256 + dx, y + dy, w, h, bank + ink);
            };
            const unsigned pixel = tile[0] & 15;
            if (pixel && combined == pixel * 0x11111111u) {
                bool same = true;
                for (auto n : data) {
                    same &= n == combined;
                }
                if (same) {
                    if (!rectangle(0, 0, 8, 8, pixel)) {
                        return false;
                    }
                    continue;
                }
            }
            for (unsigned j = 0; j < 8; ++j) {
                const unsigned ty = (cell & 2048) ? 7 - j : j;
                if (!data[ty]) {
                    continue;
                }
                auto sample = [&](unsigned i) {
                    const unsigned tx = (cell & 1024) ? 7 - i : i;
                    return (tile[ty * 4 + tx / 2] >> (4 * (tx & 1))) & 15u;
                };
                for (unsigned i = 0; i < 8;) {
                    const auto ink = sample(i);
                    unsigned end = i + 1;
                    while (end < 8 && sample(end) == ink) {
                        ++end;
                    }
                    if (ink && !rectangle(int(i), int(j), int(end - i), 1, ink)) {
                        return false;
                    }
                    i = end;
                }
            }
        }
    }
    return true;
}
} // namespace citrogx::ds
#endif
