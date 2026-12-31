#pragma once
#include <citrogx/snes.hpp>

namespace snes_test {
inline void light(unsigned& value) {
    value += 2;
}
inline void dim(unsigned& value) {
    value /= 2;
}
inline bool nativeCode() {
    using namespace citrogx::snes;
    constexpr LinkedSites targets(
        std::array{Entry<unsigned>{0x1234, light}, Entry<unsigned>{0x2000, dim}});
    unsigned value = 4;
    if (!targets.enter(0x1234, value) || targets.enter(0x1235, value) ||
        !targets.enter(0x2000, value) || value != 3) {
        return false;
    }
    const auto add = binary<8>(127, 0, true), sub = binary<16, true>(0, 0, false);
    if (!add.negative || !add.overflow || add.zero || add.carry || add.value != 128 ||
        sub.value != 65535 || sub.carry || sub.overflow) {
        return false;
    }
    Clock<60, 32000> clock;
    unsigned samples = 0;
    for (unsigned i = 0; i < 60; ++i) {
        samples += clock.advance(1);
    }
    if (samples != 32000 || clock.remainder() || clock.restore(60) || !clock.restore(1)) {
        return false;
    }
    AudioPorts ports{{1, 2, 3, 4}, true};
    if (ports.synchronize([](auto& out) {
            out[2] = 0;
            return false;
        }) ||
        ports.published[2] != 3 || !ports.pending) {
        return false;
    }
    return ports.synchronize([](auto& out) {
        out.fill(5);
        return true;
    }) && ports.synchronize([](auto&) { return false; }) &&
           ports.published[3] == 5;
}

inline bool video() {
    using namespace citrogx::snes;
    static std::array<std::uint8_t, 65536> bank{}, vram{};
    static std::array<std::uint16_t, 256> cgram{};
    static std::array<std::uint8_t, 544> oam{};
    bank.fill(0);
    vram.fill(0);
    cgram.fill(0);
    oam.fill(0);
    Changes change{};
    VideoMemory mem{vram, cgram, oam, change};
    bank[65535] = 9;
    bank[0] = 8;
    bank[1] = 7;
    VramPort port{32767};
    auto io = [&](unsigned n, std::uint8_t b) { port.write(mem, n, b); };
    auto end = transfer<1>(bank, 65535, 3, io);
    if (end != 2 || port.word != 32768 || vram[65534] != 9 || vram[65535] != 8 || vram[0] != 7 ||
        !change.dirtyByte(65534) || !change.dirtyByte(0) || change.dirtyByte(32)) {
        return false;
    }
    change = {};
    mem.writeByte(0, 7);
    if (change.dirtyByte(0)) {
        return false;
    }
    unsigned received = 0;
    const auto test = [&]<unsigned Mode>(unsigned pattern) {
        unsigned actual = 0;
        transfer<Mode, SourceStep::Fixed>(bank, 1, 4, [&](unsigned n, unsigned b) {
            actual = 16 * actual + n;
            received += b;
        });
        return actual == pattern;
    };
    if (!test.template operator()<0>(0) || !test.template operator()<1>(0x0101) ||
        !test.template operator()<2>(0) || !test.template operator()<3>(0x0011) ||
        !test.template operator()<4>(0x0123) || !test.template operator()<5>(0x0101) ||
        !test.template operator()<6>(0) || !test.template operator()<7>(0x0011) || received != 224) {
        return false;
    }
    unsigned written = 0;
    if (transfer<0, SourceStep::Decrement>(bank, 1, 0, [&](auto, auto) { ++written; }) != 1 ||
        written != 65536) {
        return false;
    }
    constexpr std::array<std::uint8_t, 3> palette{1, 2, 3};
    mem.colors(255, palette);
    if (!change.dirtyColor(0) || !change.dirtyColor(255) || cgram[255] != 513 || cgram[0] != 3 ||
        mem.objects(542, palette) || change.oam || !mem.objects(541, palette) || !change.oam ||
        oam[543] != 3) {
        return false;
    }
    ColorPort cp{511};
    cp.write(mem, 0x4d);
    cp.write(mem, 7);
    if (cp.byte != 1 || cgram[255] != 0x4d01 || cgram[0] != 7) {
        return false;
    }
    ObjectPort op{543};
    op.write(mem, 6);
    op.write(mem, 5);
    if (oam[543] != 6 || oam[512] != 5 || oam[0] == 5) {
        return false;
    }
    op.byte = 1023;
    op.write(mem, 9);
    op.write(mem, 8);
    if (oam[543] != 9 || oam[0] != 8 || op.byte != 1) {
        return false;
    }
    ScrollLatch latch{};
    std::int16_t position = 34;
    if (latch.write(position, 0xfe) || position != 34 || !latch.write(position, 0xff) ||
        position != -2) {
        return false;
    }
    const auto screen = screenMap(0x7b);
    constexpr VideoMode mode{0x29, 0x12, 0x52};
    return mode.highBG3() && mode.enabled(1) && !mode.enabled(0) && mode.tileSize(1) == 16 &&
           mode.mosaicSize(1) == 6 && screen.columns == 64 && screen.rows == 64 &&
           screen.word == 0x7800 && characterWord(0x53, true) == 0x5000 &&
           divideWords(60000, 300) == 200 && divideWords(0, 0) == 65535 &&
           multiply8(255, 255) == 65025 && divide16by8(1234, 0).remainder == 1234 &&
           divide16by8(1234, 0).quotient == 65535 && divide16by8(1234, 6).quotient == 205 &&
           divide16by8(1234, 6).remainder == 4;
}

inline bool layers() {
    using namespace citrogx;
    using namespace citrogx::snes;
    if (scrollAt<9>(510, 2, 128) != 0 || scrollAt<9>(2, 510, 128) != 0 ||
        worldOrder(false)[3] != Plane::World || worldOrder(true)[4] != Plane::BG3High) {
        return false;
    }
    std::array<ScanRow, 17> rows{};
    std::array<std::int16_t, 27> cols{};
    for (int y = 0; y < 17; ++y) {
        rows[y] = {std::int16_t(y / 4 - 5), std::int16_t(y > 12 ? 5 : -3)};
    }
    for (int x = 0; x < 27; ++x) {
        cols[x] = std::int16_t(2 - x / 6);
    }
    Layer layer{{9, 12, 27, 17}, 16, 8, {}, rows, cols};
    std::array<unsigned char, 27 * 17> hits{};
    unsigned count = 0;
    if (!scanBands(layer, [&](QuadRect d, QuadRect s) {
            ++count;
            if (!d.width || !d.height || s.x + s.width > 16 || s.y + s.height > 8 ||
                s.width != d.width || s.height != d.height) {
                return false;
            }
            for (unsigned y = 0; y < d.height; ++y) {
                for (unsigned x = 0; x < d.width; ++x) {
                    const auto i = d.x - 9 + x, j = d.y - 12 + y;
                    if (i >= 27 || j >= 17 || s.x + x != ((i + rows[j].x) & 15) ||
                        s.y + y != ((j + rows[j].y + cols[i]) & 7) || ++hits[j * 27 + i] != 1) {
                        return false;
                    }
                }
            }
            return true;
        })) {
        return false;
    }
    for (auto hit : hits) {
        if (hit != 1) {
            return false;
        }
    }
    layer.dst.height = 18;
    return count > 1 && !scanBands(layer, [](auto, auto) { return true; });
}
} // namespace snes_test
