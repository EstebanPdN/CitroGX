// Normalize one expanded resource command on the build computer. The port
// supplies a logical address for the reference and owns all file lookup.
#ifndef CITROGX_TOOLS_N64_EXPANDED_HPP
#define CITROGX_TOOLS_N64_EXPANDED_HPP

#include "fast3d.hpp"
#include <stdexcept>

namespace fast3d {

inline Command expanded(u32 high, u32 low, Address reference) {
    switch (high >> 24) {
    case 0x33: // Resource marker
        return {0, 0};
    case 0x20: // Set texture image
        return {0xfd000000u | (high & 0xffffff), reference};
    case 0x31: // Call or tail branch
        return {0x06000000u | (high & 0x10000), reference};
    case 0x32: { // The first vertex in the resource is independent of the destination slot.
        const unsigned count = (high >> 12) & 255, end = (high >> 1) & 127;
        if (!count || count > end || count > 63 || low % 16) {
            throw std::invalid_argument("invalid expanded vertex range");
        }
        return {0x04000000u | ((end - count) << 17) | (count << 10), reference, low};
    }
    case 0x42: { // Ambient and directional records can share one resource.
        const unsigned slot = low >> 24, offset = (low >> 8) & 255;
        if (slot < 0x86 || slot > 0x94 || (slot & 1) || offset > 1) {
            throw std::invalid_argument("invalid expanded light record");
        }
        return {0x03000000u | slot << 16, reference, offset * 8};
    }
    default:
        throw std::invalid_argument("unsupported expanded command");
    }
}
} // namespace fast3d

#endif
