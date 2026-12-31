// Synthetic collision geometry. No files or game resources are needed.
#include "geometry.hpp"

#include <functional>
#include <iterator>
#include <stdexcept>

namespace {
using namespace fast3d;

void require(bool ok, const char* what) {
    if (!ok) {
        throw std::runtime_error(what);
    }
}

class Fixture final : public Source {
public:
    explicit Fixture(Microcode code) : code_(code) {}

    Command command(Address list, unsigned i) const override {
        const bool ex2 = code_ == Microcode::F3DEX2;
        const bool original = code_ == Microcode::Fast3D;
        const Command end{ex2 ? 0xdf000000u : 0xb8000000u, 0};
        if (list == 1) {
            // Load six corners, emit the first two faces in a child, then use
            // another corner at the same location with a different source flag.
            const u32 load = ex2 ? 0x0100600cu : original ? 0x0450005fu : 0x0400185fu;
            const Command root[]{{load, 3},
                                 // A textured surface must be importable without reading any pixels.
                                 {0xfd100003, 0x1000},
                                 {0xf5100000, 7u << 24},
                                 {0xf3000000, 7u << 24 | 15u << 12},
                                 {0xf5100200, 0},
                                 {0xf2000000, 12u << 12 | 12u},
                                 {ex2 ? 0xd7000002u : 0xbb000001u, 0xffffffffu},
                                 {ex2 ? 0xde000000u : 0x06000000u, 2},
                                 ex2 ? Command{0x05080204, 0}
                                     : Command{0xbf000000, original ? 0x280a14u : 0x080204u},
                                 end};
            if (i < std::size(root)) {
                return root[i];
            }
        }
        if (list == 2) {
            if (original) {
                constexpr Command faces[]{{0xbf000000, 0x000a14}, {0xbf000000, 0x1e1432}};
                return i < std::size(faces) ? faces[i] : end;
            }
            return i ? end : Command{ex2 ? 0x06000204u : 0xb1000204u, 0x06040a};
        }
        throw std::out_of_range("command");
    }

    Address resolve(u64 word) const override { return word; }

    SourceVertex vertex(Address at, unsigned i) const override {
        constexpr SourceVertex corners[]{{{-32768, 1, 32767}, {}, {}, 0xffff},
                                         {{-2, 0, 3}, {}, {}, 1},
                                         {{5, 4, 0}, {}, {}, 2},
                                         {{-32768, 1, 32767}, {16, -64}, {1, 2, 3, 4}, 0xffff},
                                         {{-32768, 1, 32767}, {}, {}, 0},
                                         {{12, -8, 1}, {}, {}, 3}};
        if (at != 3 || i >= std::size(corners)) {
            throw std::out_of_range("vertex");
        }
        return corners[i];
    }

    SourceLight light(Address) const override { throw std::logic_error("unexpected light read"); }
    const u8* bytes(Address, std::size_t) const override {
        throw std::logic_error("unexpected texture read");
    }
    std::string name(Address at) const override { return std::to_string(at); }

private:
    Microcode code_;
};

void check(Microcode code) {
    Fixture source(code);
    Converter build(source, code);
    CollisionGeometry mesh;
    const CollisionGeometry::Surface road{-1, 0xff, 0xa000}, wall{8, 6, 0x4000};
    mesh.surface = road;
    build.geometry(1, {.anyOrder = true}, std::ref(mesh));
    mesh.surface = wall;
    mesh.reverseWinding = true;
    build.geometry(1, {.anyOrder = true}, std::ref(mesh));
    require(!build.warnings(), "unexpected geometry warning");

    const auto& vertices = mesh.vertices();
    require(vertices.size() == 5, "texture seam or duplicate root split a vertex");
    require(vertices[0] == CollisionGeometry::Vertex{{-32768, 1, 32767}, 0xffff}, "signed position");
    require(vertices[4].place == vertices[0].place && vertices[4].flags == 0, "lost source flag");
    const auto& faces = mesh.triangles();
    constexpr std::array<u32, 3> expected[]{{0, 1, 2}, {0, 2, 3}, {4, 1, 2},
                                            {0, 2, 1}, {0, 3, 2}, {4, 2, 1}};
    require(faces.size() == std::size(expected), "a repeated root must emit all its faces");
    for (unsigned i = 0; i < std::size(expected); ++i) {
        require(faces[i].indices == expected[i], "triangle order or winding");
        require(faces[i].surface == (i < 3 ? road : wall), "surface metadata changed");
    }
    const auto point = source.vertex(3, 1);
    mesh(point, point, point);
    require(mesh.triangles().back().indices == std::array<u32, 3>{1, 1, 1}, "degenerate face lost");
}
} // namespace

int main() {
    for (auto code : {fast3d::Microcode::Fast3D, fast3d::Microcode::F3DEX, fast3d::Microcode::F3DEX2}) {
        check(code);
    }
}
