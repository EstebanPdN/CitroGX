// Native transfers for already translated games. All offsets into VRAM are
// words unless the name includes Byte. No SNES register stream is consumed.
#pragma once
#include <array>
#include <cstdint>
#include <span>

namespace citrogx::snes {

struct ScreenMap {
    unsigned word, columns, rows;
};
constexpr ScreenMap screenMap(std::uint8_t bgsc) {
    return {unsigned(bgsc & 0xfc) << 8, bgsc & 1 ? 64u : 32u, bgsc & 2 ? 64u : 32u};
}
constexpr unsigned characterWord(std::uint8_t bgnba, bool second) {
    return ((unsigned(bgnba) >> (second ? 4 : 0)) & 15) << 12;
}
struct VideoMode {
    std::uint8_t bgmode{}, main{}, mosaic{};
    constexpr unsigned mode() const { return bgmode & 7; }
    constexpr bool highBG3() const { return mode() == 1 && (bgmode & 8); }
    constexpr bool enabled(unsigned plane) const { return plane < 5 && (main & (1u << plane)); }
    constexpr unsigned tileSize(unsigned bg) const {
        return bg < 4 ? ((bgmode & (16u << bg)) ? 16 : 8) : 0;
    }
    constexpr unsigned mosaicSize(unsigned bg) const {
        return bg < 4 && (mosaic & (1u << bg)) ? (mosaic >> 4) + 1 : 1;
    }
};

// One bit per 32-byte VRAM block. Consume it after updating all atlas
// planes that use a block. A 2 bpp tile shares a bit with its neighbor.
struct Changes {
    std::array<std::uint32_t, 64> vram{};
    std::array<std::uint32_t, 8> cgram{};
    bool oam{};
    constexpr bool dirtyByte(std::uint16_t address) const {
        return (vram[address >> 10] >> ((address >> 5) & 31)) & 1;
    }
    constexpr bool dirtyColor(std::uint8_t index) const {
        return (cgram[index >> 5] >> (index & 31)) & 1;
    }
};

// Borrows the application's state. Keep the arrays off the ARM11 stack.
struct VideoMemory {
    std::span<std::uint8_t, 65536> vram;
    std::span<std::uint16_t, 256> cgram;
    std::span<std::uint8_t, 544> oam;
    Changes& changed;

    constexpr void writeByte(std::uint16_t address, std::uint8_t value) const {
        if (vram[address] != value) {
            vram[address] = value;
            changed.vram[address >> 10] |= 1u << ((address >> 5) & 31);
        }
    }
    constexpr void colorByte(std::uint16_t address, std::uint8_t value) const {
        const unsigned index = (address >> 1) & 255;
        const unsigned shift = 8 * (address & 1);
        auto& entry = cgram[index];
        const auto next = (entry & ~(255u << shift)) | (unsigned(value) << shift);
        if (next != entry) {
            entry = std::uint16_t(next);
            changed.cgram[index >> 5] |= 1u << (index & 31);
        }
    }

    // Begins with the low byte. A final unpaired byte keeps the previous high byte.
    constexpr void colors(std::uint8_t index, std::span<const std::uint8_t> src) const {
        for (std::size_t i = 0; i < src.size(); ++index) {
            auto word = unsigned(src[i++]);
            word |= i < src.size() ? unsigned(src[i++]) << 8 : cgram[index] & 0xff00u;
            if (word != cgram[index]) {
                cgram[index] = std::uint16_t(word);
                changed.cgram[index >> 5] |= 1u << (index & 31);
            }
        }
    }
    constexpr bool objects(unsigned firstByte, std::span<const std::uint8_t> src) const {
        if (firstByte > oam.size() || src.size() > oam.size() - firstByte) {
            return false;
        }
        for (auto b : src) {
            changed.oam |= oam[firstByte] != b;
            oam[firstByte++] = b;
        }
        return true;
    }
};

// Consecutive low/high writes may be split over several DMA jobs. Choose
// increment after low or high, as in VMAIN. The 16-bit word counter wraps.
struct VramPort {
    std::uint16_t word{};
    bool afterHigh{true};
    std::uint16_t step{1};
    constexpr void write(VideoMemory mem, bool high, std::uint8_t value) {
        mem.writeByte(std::uint16_t(2u * word + high), value);
        if (high == afterHigh) {
            word = std::uint16_t(word + step);
        }
    }
};

// Preserve the byte phase across interrupted writes. Assign an even byte
// address when setting a new palette index or OBJ word address.
struct ColorPort {
    std::uint16_t byte{};
    constexpr void write(VideoMemory mem, std::uint8_t value) {
        mem.colorByte(byte, value);
        byte = (byte + 1) & 511;
    }
};
struct ObjectPort {
    std::uint16_t byte{};
    constexpr void write(VideoMemory mem, std::uint8_t value) {
        // The high table has 32 bytes. They repeat from 0x220 to 0x3ff.
        auto& out = mem.oam[byte & 512 ? 512 + (byte & 31) : byte & 511];
        mem.changed.oam |= out != value;
        out = value;
        byte = (byte + 1) & 1023;
    }
};

// The translated frontend applies paired scroll writes, low byte first.
// Return true only when the destination has received a complete word.
struct ScrollLatch {
    bool high{};
    std::uint8_t low{};
    constexpr bool write(std::int16_t& destination, std::uint8_t value) {
        if (high) {
            destination = std::int16_t(low | (unsigned(value) << 8));
        } else {
            low = value;
        }
        high = !high;
        return !high;
    }
};

enum class SourceStep { Increment, Fixed, Decrement };
// The port uses eight A-to-B transfer patterns. Mode is a compile-time
// constant. The sink receives the offset from the first B-bus port. For
// bank wrapping the caller supplies the complete 64 KiB source bank.
// A zero length register denotes 65536 bytes. Return the next source offset.
template <unsigned Mode, SourceStep Step = SourceStep::Increment, class Sink>
constexpr std::uint16_t transfer(std::span<const std::uint8_t, 65536> bank, std::uint16_t first,
                                 std::uint16_t length, Sink&& sink) {
    static_assert(Mode < 8);
    unsigned count = length ? length : 65536;
    for (unsigned i = 0; i < count; ++i) {
        unsigned port = 0;
        if constexpr (Mode == 1 || Mode == 5) {
            port = i & 1;
        }
        if constexpr (Mode == 3 || Mode == 7) {
            port = (i >> 1) & 1;
        }
        if constexpr (Mode == 4) {
            port = i & 3;
        }
        sink(port, bank[first]);
        if constexpr (Step == SourceStep::Increment) {
            ++first;
        }
        if constexpr (Step == SourceStep::Decrement) {
            --first;
        }
    }
    return first;
}

constexpr std::uint16_t divideWords(std::uint16_t dividend, std::uint16_t divisor) {
    return divisor ? std::uint16_t(dividend / divisor) : 0xffff;
}

struct Division {
    std::uint16_t quotient, remainder;
};
constexpr Division divide16by8(std::uint16_t a, std::uint8_t b) {
    if (!b) {
        return {0xffff, a};
    }
    return {std::uint16_t(a / b), std::uint16_t(a % b)};
}
constexpr std::uint16_t multiply8(std::uint8_t a, std::uint8_t b) {
    return a * b;
}

} // namespace citrogx::snes
