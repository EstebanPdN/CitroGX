// No ROM is needed. This is also the input generator for the 3DS example.
#include "fast3d.hpp"

#include <cstdio>
#include <stdexcept>

namespace {
using namespace fast3d;
class Triangle final : public Source {
public:
    explicit Triangle(Microcode code) : code_(code) {}
    Command command(Address list, unsigned index) const override {
        const bool ex2 = code_ == Microcode::F3DEX2;
        const Command end{ex2 ? 0xdf000000u : 0xb8000000u, 0};
        if (list == 1) { // Load three vertices and call the second list.
            const Command words[]{{ex2                         ? 0x01003006u
                                   : code_ == Microcode::F3DEX ? 0x04000c2fu
                                                               : 0x0420002fu,
                                   4},
                                  {ex2 ? 0xde000000u : 0x06000000u, 2},
                                  end};
            if (index < 3) {
                return words[index];
            }
        }
        if (list == 2) {
            if (!index) {
                if (ex2) {
                    return {0x05000204, 0};
                }
                return {0xbf000000, code_ == Microcode::F3DEX ? 0x000204u : 0x000a14u};
            }
            return end;
        }
        if (list == 3) { // A caller leaves smooth shading enabled.
            return index ? end : ex2 ? Command{0xd9ffffff, Smooth} : Command{0xb7000000, 0x200};
        }
        if (list == 7) { // Upload 256 colors and draw using CI4 palette 3.
            const Command words[]{{0xfd100000, 0x1000},
                                  {0xf5100100, 7u << 24},
                                  {0xf0000000, 7u << 24 | 255u << 14},
                                  {0xfd40000f, 0x2000},
                                  {0xf5400000, 7u << 24},
                                  {0xf3000000, 7u << 24 | 15u << 12},
                                  {0xf5400200, 3u << 20},
                                  {0xf2000000, 15u << 14},
                                  {0xbb000001, 0xffffffff},
                                  {0x06000000, 1},
                                  end};
            if (index < sizeof words / sizeof words[0]) {
                return words[index];
            }
        }
        if (list == 5) {
            return index ? end : Command{0xab000000, 0};
        }
        throw std::out_of_range("command");
    }
    Address resolve(u64 word) const override { return word; }
    SourceVertex vertex(Address address, unsigned index) const override {
        constexpr SourceVertex v[]{{{-84, -66, 0}, {}, {253, 76, 82, 255}},
                                   {{84, -66, 0}, {}, {44, 229, 167, 255}},
                                   {{0, 76, 0}, {}, {86, 132, 255, 255}}};
        if (address != 4 || index >= 3) {
            throw std::out_of_range("vertex");
        }
        return v[index];
    }
    SourceLight light(Address) const override { throw std::out_of_range("light"); }
    const u8* bytes(Address at, std::size_t n) const override {
        static constexpr u8 tile[8]{}, palette[32]{0xf8, 0x01};
        if (at == 0x2000 && n == sizeof tile) {
            return tile;
        }
        if (at == 0x1060 && n == 2) {
            return palette;
        }
        static constexpr u8 pixels[]{0xf8, 0x01, 0x07, 0xc1, 0x00, 0x3e};
        if (at != 6 || n != sizeof pixels) {
            throw std::out_of_range("texels");
        }
        return pixels;
    }
    std::string name(Address at) const override { return std::to_string(at); }

private:
    Microcode code_;
};

void require(bool ok, const char* message) {
    if (!ok) {
        throw std::runtime_error(message);
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 1 && argc != 3) {
        return 2;
    }
    for (auto code : {Microcode::Fast3D, Microcode::F3DEX, Microcode::F3DEX2}) {
        Triangle source(code);
        Converter build(source, code);
        const auto flat = build.list(1, {});
        const auto smooth = build.list(1, {.geometry = Smooth});
        const auto prior = build.list(1, {.before = 3});
        require(flat != smooth && prior != smooth && prior != flat, "lost caller state");
        require(smooth == build.list(1, {.geometry = Smooth}), "duplicate model");
        require(flat != build.list(1, {.geometry = CullFront}), "lost cull mode");
        require(!build.warnings(), "unexpected command warning");
        const auto rgba = build.decode(6, 0, RGBA, Bits16, 3, 1, 6);
        require(rgba == std::vector<u32>{0xff0000ff, 0xff00ff00, 0x00ff0000}, "RGBA5551");
        const auto crop = build.decode(6, 0, RGBA, Bits16, 1, 2, 4);
        require(crop == std::vector<u32>{0xff0000ff, 0x00ff0000}, "last row of a cropped texture");
        if (argc == 3 && code == Microcode::F3DEX) {
            require(build.write(argv[1], argv[2], {{"solid", flat}, {"gradient", prior}}, {}, {}),
                    "could not write the pack or the tables");
        }
        if (code == Microcode::F3DEX) {
            build.list(7, {});
            require(!build.warnings(), "CI4 palette bank");
        }
        build.list(5, {});
        require(build.warnings() == 1, "unknown command went unnoticed");
        require(!build.write("unused.bin", "unused.inc", {}, {}, {}),
                "partial conversion was exported");
    }
}
