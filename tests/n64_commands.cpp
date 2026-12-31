// Check semantics at the converter boundary with generated inputs only.
#include "expanded.hpp"
#include "geometry.hpp"
#include "citrogx/n64_transform.hpp"
#include <cstring>
#include <iterator>
#include <stdexcept>
#include <fstream>
#include <filesystem>
#include <array>

namespace {
using namespace fast3d;
namespace n64 = citrogx::n64;
constexpr Command end{0xb8000000, 0};

void check(bool value, const char* message) {
    if (!value) {
        throw std::runtime_error(message);
    }
}

class Data : public Source {
public:
    std::map<Address, std::vector<Command>> lists;
    std::array<u8, 64> matrix{};
    std::array<u8, 16> image{};
    std::array<u8, 2> entry{55, 119};
    Command command(Address list, unsigned i) const override { return lists.at(list).at(i); }
    Address resolve(u64 address) const override { return address; }
    SourceVertex vertex(Address address, unsigned i) const override {
        check(address == 0x100000004 && i < 8, "truncated vertex address");
        return {{s16(i), s16(i * i), 0}, {0, 0}, {255, 0, 0, 255}, u16(i + 10)};
    }
    SourceLight light(Address address) const override {
        check(address == 0x108 || address == 0x100, "light subrecord offset");
        return address == 0x108 ? SourceLight{{201, 37, 23}, {-30, 5, 14}}
                                : SourceLight{{12, 24, 36}, {}};
    }
    const u8* bytes(Address at, std::size_t n) const override {
        if (at == 0x200 && n == 16) {
            return image.data();
        }
        if (at == 0x300 && n == 8) {
            return image.data() + 8;
        }
        if (at == 0x400 && n == 2) {
            return entry.data();
        }
        check(at == 9 && n == matrix.size(), "matrix storage");
        return matrix.data();
    }
    std::string name(Address a) const override { return std::to_string(a); }
};

void shapes() {
    Data data;
    data.lists[1] = {expanded(0x33000000, 0, 0), expanded(0x32004008, 16, 0x100000004),
                     expanded(0x31010000, 0, 2)};
    data.lists[2] = {{0xb5000000, 0x06000204}, end};
    Converter build(data, Microcode::F3DEX);
    CollisionGeometry mesh;
    build.geometry(1, {}, std::ref(mesh));
    check(!build.warnings() && mesh.triangles().size() == 2 && mesh.vertices().size() == 4,
          "packed quad");
    check(mesh.vertices().at(0).flags == 11 && mesh.vertices().at(3).flags == 14, "offset in vertices");
    check(mesh.triangles()[0].indices == std::array<u32, 3>{0, 1, 2} &&
              mesh.triangles()[1].indices == std::array<u32, 3>{0, 2, 3},
          "diagonal and winding");
    CollisionGeometry bound;
    build.geometry(2, {.vertices = 0x100000004, .firstVertex = 2, .vertexCount = 4}, std::ref(bound));
    check(bound.triangles().size() == 2 && bound.vertices()[3].flags == 15, "caller vertex window");
    const auto image = expanded(0x2010001f, 0, 0x100000001);
    check(image.high == 0xfd10001f && image.low == 0x100000001, "image reference");
    bool rejected = false;
    try {
        expanded(0x32003006, 7, 1);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "misaligned vertex range");
}

void state() {
    Data data;
    data.lists[1] = {{0xbc000002, 0x80000040},
                     expanded(0x42860010, 0x86000100, 0x100),
                     expanded(0x42880010, 0x88000000, 0x100),
                     {0xb7000000, 0x22001},
                     {0xf9000000, 0x00000093},
                     {0xef000000, 0x00505979},
                     end};
    Converter build(data, Microcode::F3DEX, RasterPolicy::Explicit);
    const auto& look = build.look(build.material(1, {}));
    check(!build.warnings() && look.cull == N64_CULL_BACK && (look.flags & N64_OWN_LIGHT) &&
              look.light[0] == 201 && look.ambient[2] == 36 && look.direction[0] == -30,
          "lighting and culling");
    check(look.mode >= N64_MODES && look.mode != N64_BY_LAYER, "explicit pixel slot");
    const auto& p = build.pixel(look.mode - N64_MODES);
    using namespace citrogx;
    const auto expected =
        hand::pixels(hand::Over, hand::Depth{native::Compare::Greater, true}, native::Cull::None,
                     native::alphaWord(native::Compare::Greater, 147));
    check(p.alphaTest == expected.alphaTest && p.depth == expected.depth && p.blend == expected.blend,
          "independent alpha, write and depth tests");
    check(raster(0x00553078, false, true, 0).pixel.alphaTest ==
              native::alphaWord(native::Compare::Greater, 127),
          "cutout threshold");
    check(raster(0x00552c78, false, true, 0).pixel.bias > 0, "decal bias");
    check(!raster(0xffffffff, false, false, 0).valid, "unsupported blender");
    data.lists[2] = {{0xb6000000, 0x2000},
                     {0xbc000008, 0x0100ff80},
                     {0xb7000000, 0x10000},
                     {0xf8000000, 0x12345678},
                     {0xfa000000, 0x33445566},
                     {0xfb000000, 0xaabbccdd},
                     end};
    Converter layer(data, Microcode::F3DEX);
    const auto& fog = layer.look(layer.material(2, {.geometry = CullBack}));
    check(!layer.warnings() && fog.cull == N64_CULL_NONE && (fog.flags & N64_OWN_FOG) &&
              fog.fog[0] == 0x12 && fog.fogStart == 128.f / 255.f,
          "fog range and geometry clear");
}

void cycles() {
    Data data;
    // One cycle aliases TEXEL1 to the first sampler. Cycle two exchanges
    // the texture selector roles. A live second sampler must fail the export.
    constexpr u32 useTexel1 = 0xfffcf279u;
    constexpr u32 replaceD = (useTexel1 & ~(7u << 15)) | (2u << 15);
    data.lists[1] = {{0xfcffffff, replaceD}, end};
    data.lists[2] = {{0xba001402, 1u << 20}, {0xfcffffff, 0xfffe793c}, end};
    data.lists[3] = {{0xba001402, 1u << 20}, {0xfcffffff, (0xfffe793c & ~(7u << 6)) | (2u << 6)}, end};
    data.lists[4] = {{0xba001402, 1u << 20}, {0xfcffffff, (0xfffe793c & ~(7u << 6)) | (1u << 6)}, end};
    Converter build(data, Microcode::F3DEX);
    const auto word = [&](unsigned list, unsigned stage) {
        const auto& m = build.look(build.material(list, {}));
        return build.combiner(m.combiner).words[6 * stage] & 15;
    };
    check(word(1, 0) == 3 && word(2, 0) == 0 && word(3, 1) == 3 && !build.warnings(),
          "texture selector resolution");
    (void)word(4, 1);
    check(build.warnings() != 0, "second live sampler");
}

// Terms that a PICA200 stage cannot read must stop the export. Others must not.
void combiners() {
    Data data;
    constexpr u32 shade = 0xfffe793c, both = 0xffffff;
    constexpr Command two{0xba001402, 1u << 20}, texture{0xbb000001, 0xffffffff};
    const auto stage = [&](Converter& build) {
        const auto& m = build.look(build.material(1, {}));
        return build.combiner(m.combiner).words[0] & 15;
    };
    const auto refused = [&](std::vector<Command> list) {
        data.lists[1] = std::move(list);
        Converter build(data, Microcode::F3DEX);
        build.material(1, {});
        return build.warnings() != 0;
    };
    // The halves differ: the shade, then the primitive color. One cycle takes the second.
    data.lists[1] = {{0xfc000000 | both, (shade & ~(7u << 6)) | 3u << 6}, end};
    Converter single(data, Microcode::F3DEX);
    check(stage(single) == 14 && !single.warnings(), "mux half of one-cycle mode");
    check(refused({{0xfc000000 | both, shade & ~(7u << 6)}, end}), "one cycle without a cycle before it");
    // Second cycle: (shade - environment) * combined, with zero and then the environment added.
    constexpr u32 high = 0xfc000000 | (both & ~0x1ffu) | 4u << 5, low = (shade & ~(15u << 24)) | 5u << 24;
    check(refused({two, {high, low | 7u << 6}, end}), "product of a difference and the first cycle");
    check(!refused({two, {high, (low & ~(7u << 6)) | 5u << 6}, end}), "interpolation by the first cycle");
    check(refused({{high | 14u, (low & ~(7u << 6)) | 5u << 6}, end}), "primitive fraction of the detail");
    check(!refused({{high | 14u, (low & ~(15u << 24 | 7u << 6)) | 4u << 24 | 5u << 6}, end}), "unused factor");
    // A texture unit that stays on does not need a texture if no cycle reads one.
    data.lists[1] = {texture, {0xfc000000 | both, shade}, end};
    Converter plain(data, Microcode::F3DEX);
    check(plain.look(plain.material(1, {})).image == 0xffff && !plain.warnings(), "unread texture");
}

// The pictures of a converter, as open() finds them.
std::vector<std::pair<citrogx::native::Image, std::vector<u8>>> images(const Converter& build) {
    const auto path = std::filesystem::path("pictures-of-a-test.bin");
    check(!std::filesystem::exists(path) && build.writePack(path.string(), {}), "write a pack");
    std::ifstream in(path, std::ios::binary);
    const std::vector<char> file(std::istreambuf_iterator<char>(in), {});
    in.close();
    std::filesystem::remove(path);
    N64Pack pack{};
    std::memcpy(&pack, file.data(), sizeof pack);
    check(pack.size == file.size(), "pack size");
    std::vector<std::pair<citrogx::native::Image, std::vector<u8>>> out(pack.imageCount);
    for (unsigned i = 0; i < pack.imageCount; ++i) {
        const auto at = pack.imageStart + i * sizeof out[i].first;
        std::memcpy(&out[i].first, &file[at], sizeof out[i].first);
        const auto* p = reinterpret_cast<const u8*>(&file[at + out[i].first.data]);
        out[i].second.assign(p, p + out[i].first.dataSize);
    }
    return out;
}

void uploads() {
    struct Rows : Data {
        std::array<u8, 64> four{}, straight{}, turned{};
        const u8* bytes(Address at, std::size_t n) const override {
            const auto& from = at == 0x600 ? four : at == 0x700 ? straight : turned;
            check(at % 0x100 == 0 && at >= 0x600 && at <= 0x800 && n <= from.size(), "texture source");
            return from.data();
        }
    } data;
    for (unsigned i = 0; i < 64; ++i) {
        data.four[i] = u8(i * 37 + 5);
        data.straight[i] = u8(i * 29 + 3) | (i & 1);
        // Odd rows of 16 bytes have the halves of each 64-bit word exchanged.
        data.turned[i / 16 & 1 ? i ^ 4 : i] = data.straight[i];
    }
    // Two 8-bit texels of a load hold four texels of the image: 16 x 8 intensities.
    constexpr Command modulate{0xfc121824, 0xff33ffff}, on{0xbb000001, 0xffffffff};
    data.lists[1] = {{0xfd880007, 0x600}, {0xf5880200, 0x07000000}, {0xf4000000, 0x0701e01c},
                     {0xf5800200, 0}, {0xf2000000, 0x0003c01c}, modulate, on, end};
    // 8 x 4 colors, once with a line step of a quarter and once without any.
    const auto block = [&](Address from, u32 step) {
        return std::vector<Command>{{0xfd100000, from}, {0xf5100000, 0x07000000}, {0xf3000000, 0x0701f000 | step},
                                    {0xf5100400, 0}, {0xf2000000, 0x0001c00c}, modulate, on, end};
    };
    data.lists[2] = block(0x700, 0x400);
    data.lists[3] = block(0x800, 0);
    // The tile asks for a second level. Without texture LOD, there is one.
    data.lists[4] = data.lists[2];
    data.lists[4][6].high = 0xbb000801;
    Converter build(data, Microcode::F3DEX);
    unsigned image[5]{};
    for (unsigned i = 1; i < 5; ++i) {
        image[i] = build.look(build.material(i, {})).image;
    }
    check(!build.warnings(), "four-bit tile, unswapped block or inactive level");
    check(image[2] == image[3] && image[2] == image[4] && image[1] != image[2], "rows of a block");
    const auto all = images(build);
    check(all.size() == 2 && all[image[1]].first.width == 16 && all[image[1]].first.height == 8,
          "size of a four-bit tile");
}

void corners() {
    struct Colors : Data {
        SourceVertex vertex(Address, unsigned i) const override {
            return {{s16(i), s16(i * i), 0}, {0, 0}, {u8(10 * i), u8(20 * i), 30, u8(40 + i)}, 0};
        }
    } data;
    constexpr Address from = 0x100000004;
    // Texture coordinates of a loaded vertex are after the scale of one half.
    data.lists[1] = {{0xbb000001, 0x80004000}, {0xfcffffff, 0xfffe793c}, {0x04000c2f, from},
                     {0xb2140002, 0x0040ffe0}, {0xbf000000, 0x000204}, end};
    Converter build(data, Microcode::F3DEX);
    const auto& v = build.vertices(build.list(1, {.geometry = Smooth}));
    check(!build.warnings() && v.at(1).s == 0x80 && v[1].t == -0x80 && !v[0].s, "scaled texture coordinates");
    data.lists[1][3].low = 0x7fff0000;
    Converter large(data, Microcode::F3DEX);
    large.list(1, {});
    check(large.warnings() != 0, "texture coordinates out of range");

    // A flat triangle has the color of the vertex that the first microcode names.
    data.lists[2] = {{0x0420002f, from}, {0xbf000000, 0x01000a14}, end};
    Converter named(data, Microcode::Fast3D);
    const auto& flat = named.vertices(named.list(2, {}));
    check(!named.warnings() && flat.size() == 3 && flat[0].x == 1 && flat[1].x == 2 && flat[2].x == 0 &&
              flat[0].color[0] == 10 && flat[1].color[0] == 10 && flat[2].color[1] == 20 &&
              flat[1].color[3] == 42, "flag vertex and winding");
    const auto& smooth = named.vertices(named.list(2, {.geometry = Smooth}));
    check(smooth[0].x == 0 && smooth[1].color[0] == 10 && smooth[2].color[0] == 20, "smooth colors");

    // With light, one normal gives one shade to a flat triangle.
    data.lists[3] = {{0x04000c2f, from}, {0xbf000000, 0x000204}, end};
    Converter lit(data, Microcode::F3DEX);
    const auto& same = lit.vertices(lit.list(3, {.geometry = Lighting}));
    const auto& each = lit.vertices(lit.list(3, {.geometry = Lighting | Smooth}));
    check(!lit.warnings() && same[1].color[0] == 0 && same[2].color[0] == 0 && each[1].color[0] == 10,
          "normals of flat shading");
    for (unsigned i = 0; i < 4; ++i) {
        data.matrix[10 * i + 1] = 1;
    }
    data.matrix[25] = 4;
    data.lists[4] = {{0x04000c2f, from}, {0x01020040, 9}, {0x04040420, from}, {0xbf000000, 0x000204}, end};
    Converter split(data, Microcode::F3DEX);
    split.list(4, {.geometry = Lighting | Smooth});
    check(!split.warnings(), "smooth light across two matrices");
    split.list(4, {.geometry = Lighting});
    check(split.warnings() != 0, "flat light across two matrices");
}

void screen() {
    Data data;
    data.lists[1] = {
        {0xfe000000, 1},          {0xff000000, 1},          {0xef300000, 4}, {0xee000000, 0x43210012},
        {0xed004008, 0x00100120}, {0xf7000000, 0x12341234}, {0xf64fc3bc, 0}, end};
    Converter build(data, Microcode::F3DEX);
    auto draws = build.rectangles(1);
    const auto& a = draws.at(0);
    check(draws.size() == 1 && a.depthTarget && a.primitiveDepth && a.depth == 0x4321 && a.clipped &&
              a.clip.left == 4 && a.clip.top == 8 && a.cycle == 3 && a.box.right == 1276 &&
              a.box.bottom == 956 && a.fill == 0x12341234,
          "depth fill and clip");
    data.lists[2] = {{0xba001402, 2u << 20},
                     {0xe501c01c, 0x02000000},
                     {0xb4000000, 0xffe00020},
                     {0xb3000000, 0x1000fc00},
                     end};
    draws = build.rectangles(2);
    const auto& b = draws.at(0);
    check(!build.warnings() && b.textured && b.tile.flip && b.tile.copy && b.tileNumber == 2 &&
              b.tile.s == -32 && b.tile.t == 32 && b.tile.ds == 4096 && b.tile.dt == -1024,
          "flipped copy");
    build.list(1, {});
    check(build.warnings() != 0, "mesh must not swallow a screen fill");
}

void palette() {
    Data data;
    // Upload two rows. Replace the second in a separate block. Select just
    // that row and one IA16 palette entry. The first row has no palette.
    data.image.fill(5);
    data.image[0] = 99;
    data.lists[1] = {{0xfd480007, 0x200},      {0xf5480000, 0x07000000}, {0xf3000000, 0x0700f000},
                     {0xfd480007, 0x300},      {0xf5480001, 0x07000000}, {0xf3000000, 0x07007000},
                     {0xfd100000, 0x400},      {0xf5100105, 0x07000000}, {0xf0000000, 0x07000000},
                     {0xba000e02, 0x0000c000}, {0xf5480201, 0},          {0xf2000000, 0x0001c000},
                     {0xbb000001, 0xffffffff}, {0xfc121824, 0xff33ffff}, end};
    Converter build(data, Microcode::F3DEX);
    const auto index = build.material(1, {});
    check(!build.warnings() && build.look(index).image == 0, "partial CI8 palette");
    data.image[8] = 6;
    try {
        build.material(1, {});
        throw std::runtime_error("missing palette entry was accepted");
    } catch (const std::invalid_argument&) {
    }
}

void trilinear() {
    struct Pair : Data {
        std::array<u8, 2048> base{}, authored{};
        const u8* bytes(Address at, std::size_t n) const override {
            check(n == base.size() && (at == 0x1000 || at == 0x2000), "texture source");
            return at == 0x1000 ? base.data() : authored.data();
        }
    } data;
    // Red in tile zero. A green and blue checker in tile one proves that the lower
    // level is neither the first texel nor a mip generated from the base color.
    for (unsigned i = 0; i < data.base.size(); i += 2) {
        data.base[i] = 0xf8;
        data.base[i+1] = 1;
        data.authored[i] = (i & 2) ? 0x07 : 0;
        data.authored[i+1] = (i & 2) ? 0xc1 : 0x3f;
    }
    data.lists[1] = {
        {0xba001402, 1u << 20}, {0xba001001, 1u << 16}, // two cycles and texture LOD
        {0xfc26a1ff, 0x1ffc923c}, // mix texels by LOD, pass RGB through, take shade alpha
        {0xf5101000, 0}, {0xf2000000, 0x0007c07c},
        {0xf5101100, 0x01000000}, {0xf2000000, 0x0107c07c},
        {0xfd100000, 0x1000}, {0xf5100000, 0x07000000}, {0xf3000000, 0x073ff000},
        {0xfd100000, 0x2000}, {0xf5100100, 0x07000000}, {0xf3000000, 0x073ff000},
        {0xbb000801, 0xffffffff}, end};
    Converter build(data, Microcode::F3DEX);
    const unsigned material = build.material(1, {});
    check(!build.warnings(), "matched trilinear tile pair");
    const auto image = build.look(material).image;
    const auto bin = std::filesystem::path("paired-texture.bin");
    const auto table = std::filesystem::path("paired-texture.inc");
    check(!std::filesystem::exists(bin) && !std::filesystem::exists(table), "fixture already exists");
    check(build.write(bin.string(), table.string(), {}, {}, {}), "write trilinear pack");
    std::ifstream in(bin, std::ios::binary);
    N64Pack pack{};
    in.read(reinterpret_cast<char*>(&pack), sizeof pack);
    check(image < pack.imageCount, "material has a packed texture");
    citrogx::native::Image header{};
    const auto at = pack.imageStart + image * sizeof header;
    in.seekg(at);
    in.read(reinterpret_cast<char*>(&header), sizeof header);
    check(header.levels == 2 && header.maxLevel == 8 && header.dataSize == 2560 &&
          header.flags & citrogx::native::ImageBlended, "mip header");
    std::array<u16,1280> pixels{};
    in.seekg(at + header.data);
    in.read(reinterpret_cast<char*>(pixels.data()), sizeof pixels);
    check(bool(in), "mip bytes");
    in.close();
    std::filesystem::remove(bin);
    std::filesystem::remove(table);
    for (unsigned i = 0; i < pixels.size(); ++i) {
        check(pixels[i] == (i < 1024 ? 0xf801 : 0x0421), "authored level box filter");
    }

    auto reject = [&] {
        Converter bad(data, Microcode::F3DEX);
        bad.material(1, {});
        check(bad.warnings() && !bad.write(bin.string(), table.string(), {}, {}, {}),
              "refuse an unsupported mip pair");
    };
    data.lists[1][13].high = 0xbb001001; // two extra levels
    reject();
    data.lists[1][13].high = 0xbb000801;
    data.lists[1][6].low = 0x0103c03c; // second tile has different coordinates
    reject();
    data.lists[1][6].low = 0x0107c07c;
    data.lists[1][2].high = 0xfc121824; // unrelated combiner
    reject();
}

void matrices() {
    Data data;
    for (unsigned i = 0; i < 4; ++i) {
        data.matrix[10 * i + 1] = 1;
    }
    data.matrix[25] = 4;
    data.matrix[56] = 0x80; // translate X by 4.5 in the packed signed 16.16 matrix
    constexpr Command v{0x04000c2f, 0x100000004}, tri{0xbf000000, 0x000204};
    data.lists[1] = {{0x01060040, 9},
                     v,
                     {0xb2100000, 0x12345678},
                     {0xb2140002, 0x43212345},
                     tri,
                     {0xbd000000, 0},
                     v,
                     tri,
                     end};
    Converter build(data, Microcode::F3DEX);
    const auto index = build.list(1, {.geometry = Smooth});
    const auto& vtx = build.vertices(index);
    check(vtx.size() == 6 && vtx[0].color[1] == 0x34 && vtx[1].s == 0x4321 && vtx[1].t == 0x2345 &&
              vtx[2].matrix == 0 && vtx[3].matrix == 3,
          "modified corners and palette indices");
    const auto& palette = build.matrices(index);
    check(!build.warnings() && palette.size() == 2 && palette[0].m[0][3] == 4.5f &&
              palette[1].m[0][3] == 0.f,
          "matrix load, pop and vertex latching");
    n64::ModelStack<2> stack;
    check(stack.push() && !stack.push(), "bounded push");
    stack.load(palette[0]);
    stack.multiply(palette[0]);
    check(stack.top().m[0][3] == 9.f && stack.pop() && !stack.pop(), "composition and underflow");
    data.lists[2] = {
        {0xda380002, 9}, {0x01003006, 0x100000004}, {0x05000204, 0}, {0xd8380002, 64}, {0xdf000000, 0}};
    Converter ex2(data, Microcode::F3DEX2);
    check(ex2.matrices(ex2.list(2, {})).at(0).m[0][3] == 4.5f && !ex2.warnings(),
          "F3DEX2 matrix flags");
}
} // namespace

int main() {
    shapes();
    state();
    cycles();
    combiners();
    uploads();
    corners();
    screen();
    matrices();
    palette();
    trilinear();
}
