// The size limit of the display transfer unit, and tiles for the pictures below it.
#pragma once
#include "citrogx/native_format.h"

#include <cstdint>

namespace citrogx::detail {

// On a console, a transfer with an output below 64 x 64 pixels can stop without its interrupt.
// The queue then waits forever. An emulator completes it.
constexpr unsigned kLeastTransfer = 64;
constexpr bool transfers(unsigned width, unsigned height) {
    return width >= kLeastTransfer && height >= kLeastTransfer;
}
constexpr bool transfers(std::uint32_t dimensions) { // GX_BUFFER_DIM
    return transfers(dimensions & 0xFFFF, dimensions >> 16);
}

// Put the tiles of a small picture in the order of the GPU, as the transfer unit does without a flip.
// Both sides are multiples of eight. `pack` changes one texel to the format of the image.
template <class Texel, class Pack>
void tile(Texel* to, const std::uint32_t* from, unsigned width, unsigned rows, Pack pack) {
    for (unsigned y = 0; y < rows; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            to[native::texelIndex(x, y, width)] = pack(from[y * width + x]);
        }
    }
}

} // namespace citrogx::detail
