// Native N64 models: lists with complete combiners, one light, reflections and fog of the depth.
#include "painter_parts.hpp"
#include "record_parts.hpp"
#include "matrix.hpp"
#include "citrogx/hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace citrogx {
namespace {

#include "n64_paths.inc"
using namespace native;

// A decal is nearer by this part of its distance. Coplanar triangles need less than 1 / 10,000.
constexpr float kDecal = 0.002f;
// Coverage of the N64 keeps texels with an alpha above 0.3 at the edges.
constexpr u32 kEdge = alphaWord(Compare::Greater, 77);

constexpr N64Pixel pixelOf(hand::Blend blend, hand::Depth depth, u32 alphaTest, float bias) {
    const PixelState p = hand::pixels(blend, depth, Cull::None, alphaTest);
    return {p.alphaTest, p.blend, p.depth, bias};
}
constexpr u32 kAll = alphaWord(Compare::Always, 0), kSome = alphaWord(Compare::Greater, 0);
constexpr N64Pixel kModes[N64_MODES]{
    pixelOf(hand::Opaque, hand::NoDepth, kAll, 0),
    pixelOf(hand::Opaque, hand::NoDepth, kEdge, 0),
    pixelOf(hand::Over, hand::NoDepth, kAll, 0),
    pixelOf(hand::Opaque, hand::DepthWritten, kAll, 0),
    pixelOf(hand::Opaque, hand::DepthTested, kAll, kDecal),
    pixelOf(hand::Opaque, hand::DepthWritten, kEdge, 0),
    pixelOf(hand::Over, hand::DepthTested, kAll, 0),
    pixelOf(hand::Over, hand::DepthTested, kAll, kDecal),
    pixelOf(hand::Over, hand::DepthWritten, kAll, 0),
    pixelOf(hand::Over, hand::DepthTested, kSome, 0),
};
// Color read, color write, depth read and depth write masks in byte order.
u32 accessOf(const N64Pixel& p) {
    const bool blends = p.blend != kNoBlend && p.blend != kCover;
    return (blends ? 15u : 0u) | (p.depth & (kWriteColor | kWriteAlpha) ? 15u << 8 : 0u) |
           (p.depth & 1 ? 3u << 16 : 0u) | (p.depth & kWriteDepth ? 3u << 24 : 0u);
}

u32 rgba(const std::uint8_t (&c)[4]) {
    return u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16 | u32(c[3]) << 24;
}

} // namespace

// ---- Banks ----

namespace n64 {

static bool validCombiners(const N64Combiner* table, unsigned count) {
    if (!table || !count || count > 256) {
        return false;
    }
    for (unsigned i = 0; i < count; ++i) {
        const auto& c = table[i];
        if (!c.count || c.count > N64_COMBINER_WORDS || c.count % 2 || c.stages > 6) {
            return false;
        }
    }
    return true;
}

static bool openData(Bank& bank, const N64Pack* pack) {
    bank = {};
    if (!pack || reinterpret_cast<std::uintptr_t>(pack) % kGpuAlign || pack->magic != N64_PACK_MAGIC ||
        pack->version != N64_PACK_VERSION || pack->size < sizeof(N64Pack)) {
        return false;
    }
    const auto inside = [&](std::uint64_t start, std::uint64_t count, unsigned size, unsigned align) {
        return start % align == 0 && start + count * size <= pack->size;
    };
    if (!inside(pack->imageStart, pack->imageCount, sizeof(Image), 4) ||
        !inside(pack->vertexStart, pack->vertexCount, sizeof(N64Vertex), 16) ||
        !inside(pack->indexStart, pack->indexCount, 2, 2) ||
        !inside(pack->combinerStart, pack->combinerCount, sizeof(N64Combiner), 4) ||
        !inside(pack->pixelStart, pack->pixelCount, sizeof(N64Pixel), 4) ||
        !inside(pack->materialStart, pack->materialCount, sizeof(N64Material), 4) ||
        !inside(pack->partStart, pack->partCount, sizeof(N64FilePart), 4) ||
        !inside(pack->listStart, pack->listCount, sizeof(N64FileList), 4) ||
        !inside(pack->extraStart, pack->extraSize, 1, 4)) {
        return false;
    }
    const auto* base = reinterpret_cast<const std::uint8_t*>(pack);
    const auto* images = reinterpret_cast<const Image*>(base + pack->imageStart);
    for (unsigned i = 0; i < pack->imageCount; ++i) {
        const Image& t = images[i];
        const std::int64_t at = reinterpret_cast<const std::uint8_t*>(&t) - base + std::int64_t(t.data);
        if (at < 0 || at % kGpuAlign || at + t.dataSize > pack->size || t.widthLog2 < 3 ||
            t.widthLog2 > 10 || t.heightLog2 < 3 || t.heightLog2 > 10 ||
            t.format > PixelFormat::ETC1A4) {
            return false;
        }
        if (std::uint64_t(t.dataSize) * 8 <
            std::uint64_t(bitsPerPixel(t.format)) << (t.widthLog2 + t.heightLog2)) {
            return false;
        }
        if (t.levels > 1 && (t.levels != 2 || t.format != PixelFormat::RGBA5551 ||
            t.widthLog2 < 4 || t.heightLog2 < 4 ||
            t.dataSize < (5u << (t.widthLog2 + t.heightLog2 - 1)))) {
            return false;
        }
    }
    bank.pack = pack;
    bank.images = images;
    bank.vertices = reinterpret_cast<const N64Vertex*>(base + pack->vertexStart);
    bank.indices = reinterpret_cast<const std::uint16_t*>(base + pack->indexStart);
    return true;
}

bool open(Bank& bank, const N64Pack* pack, const N64Tables& tables) {
    if (!openData(bank, pack)) {
        return false;
    }
    if (pack->key != tables.key || !validCombiners(tables.combiners, tables.combinerCount) ||
        (tables.pixelCount && !tables.pixels) || tables.pixelCount >= N64_BY_LAYER - N64_MODES) {
        bank = {};
        return false;
    }
    bank.tables = tables;
    fileLoaded(pack, pack->size);
    return true;
}

bool open(Bank& bank, const N64Pack* pack) {
    if (!openData(bank, pack)) {
        return false;
    }
    const auto* base = reinterpret_cast<const std::uint8_t*>(pack);
    const auto* materials = reinterpret_cast<const N64Material*>(base + pack->materialStart);
    const auto* fileParts = reinterpret_cast<const N64FilePart*>(base + pack->partStart);
    const auto* fileLists = reinterpret_cast<const N64FileList*>(base + pack->listStart);
    const auto* combiners = reinterpret_cast<const N64Combiner*>(base + pack->combinerStart);
    bool good = validCombiners(combiners, pack->combinerCount) &&
                pack->pixelCount < N64_BY_LAYER - N64_MODES;
    for (unsigned i = 0; i < pack->materialCount && good; ++i) {
        const N64Material& m = materials[i];
        good = m.combiner < pack->combinerCount && m.scroll <= N64_SCROLLS &&
               (m.mode < N64_MODES + pack->pixelCount || m.mode == N64_BY_LAYER) &&
               (m.image == 0xFFFF || m.image < pack->imageCount);
    }
    constexpr u32 kLoose = ~0u; // A part whose vertices come from the program.
    for (unsigned i = 0; i < pack->partCount && good; ++i) {
        const N64FilePart& p = fileParts[i];
        good = (p.material < pack->materialCount || p.material == kLoose) && p.indexCount &&
               p.indexCount % 3 == 0 &&
               std::uint64_t(p.firstIndex) + p.indexCount <= pack->indexCount;
    }
    for (unsigned i = 0; i < pack->listCount && good; ++i) {
        const N64FileList& l = fileLists[i];
        good = std::uint64_t(l.firstPart) + l.partCount <= pack->partCount &&
               l.firstVertex <= pack->vertexCount;
    }
    void* memory = good ? std::malloc(pack->listCount * sizeof(N64List) + pack->partCount * sizeof(N64Part) + 1)
                        : nullptr;
    if (!memory) {
        bank = {};
        return false;
    }
    auto* lists = static_cast<N64List*>(memory);
    auto* parts = reinterpret_cast<N64Part*>(lists + pack->listCount);
    for (unsigned i = 0; i < pack->partCount; ++i) {
        const u32 material = fileParts[i].material;
        parts[i] = {material == kLoose ? nullptr : materials + material, fileParts[i].firstIndex,
                    fileParts[i].indexCount};
    }
    for (unsigned i = 0; i < pack->listCount; ++i) {
        const N64FileList& l = fileLists[i];
        N64List& list = lists[i];
        list = {parts + l.firstPart, l.partCount, l.flags, l.firstVertex, {}, {}, {}, {}};
        std::copy(l.center, l.center + 3, list.center);
        std::copy(l.extent, l.extent + 3, list.extent);
        std::copy(l.primitive, l.primitive + 4, list.primitive);
        std::copy(l.environment, l.environment + 4, list.environment);
    }
    bank.memory = memory;
    bank.materials = materials;
    bank.materialCount = pack->materialCount;
    bank.lists = lists;
    bank.listCount = pack->listCount;
    bank.tables = {pack->key, combiners, pack->combinerCount, reinterpret_cast<const N64Pixel*>(base + pack->pixelStart),
                   pack->pixelCount};
    fileLoaded(pack, pack->size);
    return true;
}

void close(Bank& bank) {
    if (bank.pack) {
        memoryTaken(bank.pack, bank.pack->size);
    }
    std::free(bank.memory);
    bank = {};
}

const Image* image(const Bank& bank, std::uint32_t number) {
    return bank.pack && number < bank.pack->imageCount ? bank.images + number : nullptr;
}

const std::uint16_t* indices(const Bank& bank, const N64List& list) {
    if (!bank.pack || !(list.flags & N64_LOOSE) || !list.parts || !list.partCount) {
        return nullptr;
    }
    const N64Part& part = list.parts[0];
    return std::uint64_t(part.firstIndex) + part.indexCount <= bank.pack->indexCount
               ? bank.indices + part.firstIndex
               : nullptr;
}

// ---- Record ----

static const N64State* kept(const N64State& state) {
    auto& last = openRecord().lastN64State;
    if (last && !std::memcmp(last, &state, sizeof state)) {
        return last;
    }
    auto* copy = keep<N64State>();
    if (copy) {
        *copy = state;
        last = copy;
    }
    return copy;
}

void draw(const Bank& bank, const N64List& list, const Pose* pose, const N64State& state) {
    if (!bank.pack || !pose || !pose->now || !list.partCount) {
        return;
    }
    const N64State* s = kept(state);
    auto* e = s ? openRecord().add<N64Entry>(Kind::N64) : nullptr;
    if (e) {
        *e = {{e->next, e->kind}, &bank, s, pose, &list, nullptr, nullptr, nullptr, 0, nullptr};
    }
}

void draw(const Bank& bank, const N64Material& material, const Pose* pose, const N64State& state,
          const N64Vertex* vertices, const std::uint16_t* indices, unsigned count, const Image* image) {
    if (!bank.tables.combiners || !bank.tables.combinerCount || !pose || !pose->now || !vertices || !count || count % 3 ||
        (!indices && (count % 6 || count > kMostIndices))) {
        return;
    }
    const N64State* s = kept(state);
    auto* e = s ? openRecord().add<N64Entry>(Kind::N64) : nullptr;
    if (e) {
        *e = {{e->next, e->kind}, &bank, s, pose, nullptr, &material, vertices, indices, count, image};
    }
}

} // namespace n64

// ---- State ----

void Painter::depthBias(float bias) {
    if (bias == bias_) {
        return;
    }
    bias_ = bias;
    const u32 map[2]{float24(-1 - bias), 0};
    w_->run(reg::DepthMapScale, map, 2);
}

void Painter::n64Image(const N64Material& m, const Image* t) {
    if (t && (t->widthLog2 < 3 || t->widthLog2 > 10 || t->heightLog2 < 3 || t->heightLog2 > 10 ||
              t->format > PixelFormat::ETC1A4)) {
        t = nullptr;
    }
    if (t) {
        static constexpr u32 wrap[4]{0, 2, 3, 0}; // Edge, repeat, mirror
        const u32 smooth = m.flags & N64_POINTS ? 0u : 6u;
        const bool mip = smooth && t->format == PixelFormat::RGBA5551 && t->levels == 2 &&
                         (t->flags & ImageBlended) && t->widthLog2 >= 4 && t->heightLog2 >= 4 &&
                         t->dataSize >= (5u << (t->widthLog2 + t->heightLog2 - 1));
        const u32 v[6]{
            0,
            1u << (16 + t->widthLog2) | 1u << t->heightLog2,
            smooth | wrap[m.wrapT & 3] << 8 | wrap[m.wrapS & 3] << 12 | (mip ? 1u << 24 : 0),
            mip ? 1u << 16 : 0,
            video_.image(reinterpret_cast<const u8*>(t) + t->data, t->dataSize,
                         bitsPerPixel(t->format) == 4) >>
                3,
            u32(t->format),
        };
        u32* kept = unit_[0];
        if (std::memcmp(v, kept, sizeof v)) {
            newImage_ |= v[4] != kept[4] || v[5] != kept[5];
            w_->run(reg::kUnitBorder[0], v, 5);
            if (v[5] != kept[5]) {
                w_->one(reg::kUnitType[0], v[5]);
            }
            std::copy(v, v + 6, kept);
        }
    }
    if (newImage_) { // The GPU can show texels that it kept of the image before.
        w_->one(reg::UnitConfig, 1u << 16, 4);
        newImage_ = false;
    }
    set(reg::UnitConfig, (t ? 1u : 0u) | 1u << 12, units_, 0xB);
}

void Painter::n64Material(const n64::Bank& bank, const N64Material& m, const N64State& s,
                          const Image* own) {
    if (&m == n64Material_ && &s == n64State_ && own == n64Own_ && &bank == n64Bank_) {
        return;
    }
    n64Bank_ = &bank;
    n64Material_ = &m;
    n64State_ = &s;
    n64Own_ = own;
    last_ = nullptr; // The next surface sends its state again.

    const unsigned number = m.mode != N64_BY_LAYER ? m.mode : s.mode;
    const N64Pixel& pixel = number < N64_MODES ? kModes[number]
                            : number - N64_MODES < bank.tables.pixelCount
                                ? bank.tables.pixels[number - N64_MODES]
                                : kModes[0];
    // A layer has no depth buffer, and it keeps the alpha of what is drawn.
    const bool layer = cellX_ >= 0;
    if (const u32 access = layer ? 0x00000F0F : accessOf(pixel); access != access_) {
        access_ = access;
        const u32 v[4]{access_ & 255, access_ >> 8 & 255, access_ >> 16 & 255, access_ >> 24};
        w_->one(reg::PictureFlush, 1);
        w_->one(reg::PictureInvalidate, 1);
        w_->run(reg::ColorRead, v, 4);
    }
    set(reg::StencilTest, 0, marks_);
    set(reg::StencilOperation, 0, markOperation_);
    // Front faces wind counterclockwise, as on the N64.
    static constexpr u8 cull[2][4]{{0, 2, 1, 0}, {0, 1, 2, 0}};
    set(reg::FaceCulling, cull[s.mirrored & 1][m.cull & 3], cull_);
    set(reg::AlphaTest, pixel.alphaTest, alphaTest_);
    set(reg::DepthColorMask, layer ? kWriteColor | kWriteAlpha : pixel.depth, depth_);
    set(reg::BlendFunction, layer && pixel.blend == kCover ? kNoBlend : pixel.blend, blend_);
    set(reg::LogicOperation, 0, logic_);
    set(reg::ColorOperation, kBlending, operation_, 7);
    depthBias(pixel.bias);

    // Rows for the coordinates of a vertex, or for its normal in the space of the camera.
    float s0 = m.uv[2] + s.offset[0], t0 = m.uv[3] + s.offset[1];
    if (m.scroll) {
        const auto& way = s.scroll[(m.scroll - 1) % N64_SCROLLS];
        s0 += way[0] * m.scrollBy[0], t0 += way[1] * m.scrollBy[1];
    }
    float rows[2][4]{{m.uv[0], 0, 0, s0}, {0, m.uv[1], 0, t0}};
    if (m.flags & N64_REFLECT) {
        const unsigned right = m.flags & N64_REFLECT_TURNED ? 1 : 0;
        for (unsigned r = 0; r < 2; ++r) {
            const unsigned axis = r ^ right;
            for (unsigned c = 0; c < 3; ++c) {
                rows[r][c] = m.uv[r] * (m.flags & N64_WORLD_REFLECT ? view_.m[c][axis] * viewSize_
                                                                    : float(c == axis));
            }
        }
    }
    const Image* image = m.image < (bank.pack ? bank.pack->imageCount : 0) ? bank.images + m.image : nullptr;
    if (m.flags & N64_PICTURE && s.picture) { // The screen lies on its side, thus t of the copy runs along s.
        const Cover& c = covers_[unsigned(Copy::Soft)];
        image = fixed_.copies[unsigned(Copy::Soft)];
        const float wide = float(std::max(m.pictureS >> 4, 1)), high = float(std::max(m.pictureT >> 4, 1));
        for (unsigned i = 0; i < 4; ++i) {
            const bool last = i == 3;
            // The t of an image is 1 at its top.
            const float across = (rows[0][i] + (last ? m.pictureS & 15 : 0)) / wide;
            const float down = ((last ? 1 + (m.pictureT & 15) : 0) - rows[1][i]) / high;
            rows[0][i] = down * c.u1 + (last ? c.u0 : 0);
            rows[1][i] = across * c.v1 + (last ? c.v0 : 0);
        }
    }
    n64Image(m, own ? own : image);
    uniforms(R_Texture, 2, rows);

    const N64Combiner& c = bank.tables.combiners[std::min<u32>(m.combiner, bank.tables.combinerCount - 1)];
    if (combiner_ != &c) {
        combiner_ = &c;
        constantMask_ = 0;
        w_->copy(c.words, c.count);
    }
    const auto& primitive = m.flags & N64_OWN_PRIMITIVE ? m.primitive : s.primitive;
    const auto& environment = m.flags & N64_OWN_ENVIRONMENT ? m.environment : s.environment;
    const auto& fog = m.flags & N64_OWN_FOG ? m.fog : s.fog;
    const auto value = [&](unsigned kind) -> u32 {
        switch (kind) {
        case N64_ONE:
            return ~0u;
        case N64_PRIMITIVE:
            return rgba(primitive);
        case N64_ENVIRONMENT:
            return rgba(environment);
        case N64_PRIMITIVE_ALPHA:
            return primitive[3] * 0x01010101u;
        case N64_ENVIRONMENT_ALPHA:
            return environment[3] * 0x01010101u;
        case N64_FOG:
            return rgba(fog);
        default:
            return 0;
        }
    };
    for (unsigned i = 0; i < c.stages && i < 6; ++i) {
        if (!(c.color[i] | c.alpha[i])) {
            continue;
        }
        // One channel can be a literal while the other comes from the draw.
        const u32 literal = c.words[6 * i + 4];
        const u32 rgb = c.color[i] ? value(c.color[i]) : literal;
        const u32 alpha = c.alpha[i] ? value(c.alpha[i]) : literal;
        const u32 color = (rgb & 0xFFFFFF) | (alpha & 0xFF000000);
        if (!(constantMask_ >> i & 1) || constants_[i] != color) {
            constantMask_ |= 1u << i;
            constants_[i] = color;
            w_->one(reg::kStage[i] + 3, color);
        }
    }

    u32 flags = m.flags & (N64_LIT | N64_REFLECT | N64_FOGGED) & (s.unlit ? ~u32(N64_LIT) : ~0u);
    if (flags & (N64_LIT | N64_REFLECT)) {
        flags |= 8;
    }
    if (flags & N64_LIT) {
        const bool own = m.flags & N64_OWN_LIGHT;
        const auto& ambient = own ? m.ambient : s.ambient;
        const auto& light = own ? m.light : s.light;
        const auto& way = own ? m.direction : s.direction;
        float x = way[0], y = way[1], z = way[2];
        if (m.flags & N64_WORLD_LIGHT) {
            const auto(*v)[4] = view_.m;
            const float a = x, b = y, d = z;
            x = v[0][0] * a + v[0][1] * b + v[0][2] * d;
            y = v[1][0] * a + v[1][1] * b + v[1][2] * d;
            z = v[2][0] * a + v[2][1] * b + v[2][2] * d;
        }
        const float length = x * x + y * y + z * z;
        const float by = length > 0 ? 1 / std::sqrt(length) : 0.f;
        constexpr float part = 1 / 255.f;
        const float light3[3][4]{{ambient[0] * part, ambient[1] * part, ambient[2] * part, 0},
                               {x * by, y * by, z * by, 0},
                               {light[0] * part, light[1] * part, light[2] * part, 0}};
        static_assert(R_LightPlace0 == R_Ambient + 1 && R_LightColor0 == R_Ambient + 2);
        uniforms(R_Ambient, 3, light3);
    }
    if (flags & N64_FOGGED) {
        const bool own = m.flags & N64_OWN_FOG;
        const float row[1][4]{{own ? m.fogScale : s.fogScale, own ? m.fogStart : s.fogStart, 0, 0}};
        uniforms(R_Fog, 1, row);
    }
    if (fixed_.n64Paths) {
        // Each entry has already selected all four IFU branches, including the normal transform.
        set(reg::VertexEntry, 0x7fff0000u | n64Entries[flags & 7], entry_);
    } else {
        set(reg::VertexEntry, fixed_.entry[0], entry_);
        set(reg::Bools, 0x7FFF0000 | flags, bools_);
    }
}

// Positions, coordinates and color or normal. The other two slots keep fixed values.
void Painter::n64Vertices(u32 at, bool lit) {
    const u32 place = at - kVideoMemory, key = 0x80000000u | u32(lit);
    if (key == format_) {
        if (place != n64Place_) {
            w_->one(reg::VertexBuffer0, n64Place_ = place);
        }
        return;
    }
    format_ = key;
    n64Place_ = place;
    enum : u32 { SignedByte = 0, Byte = 1, Short = 2 };
    constexpr u32 missing = 1u << 1 | 1u << 3;
    const u32 format[2]{(Short | 3 << 2) | (Short | 1 << 2) << 8 | ((lit ? SignedByte : Byte) | 3 << 2) << 16,
                        missing << 16 | 4u << 28};
    w_->run(reg::VertexFormatLow, format, 2);
    const u32 buffer[3]{place, 2u << 4 | 4u << 8, u32(sizeof(N64Vertex)) << 16 | 3u << 28};
    w_->run(reg::VertexBuffer0, buffer, 3);
    constants(missing);
}

// ---- Draws ----

void Painter::n64(const N64Entry& e) {
    if (cellX_ >= 0 && !layer_) { // The silhouettes have no memory here.
        return;
    }
    const unsigned count = std::min<unsigned>(e.pose->count, kGroupMatrices);
    Matrix spare[kGroupMatrices];
    const Matrix* m[kGroupMatrices];
    bool uneven = false;
    for (unsigned k = 0; k < count; ++k) {
        m[k] = inFront(*e.pose, k, spare[k], uneven);
    }
    if (!count) {
        return;
    }
    if (e.list && count == 1) {
        Planes planes;
        planesOf(*m[0], planes);
        if (crossing(planes, e.list->center, e.list->extent, kAllPlanes) == kOutside) {
            for (unsigned p = 0; p < e.list->partCount; ++p) {
                count_.culled += e.list->parts[p].indexCount / 3;
            }
            return;
        }
    }
    bool ready = false;
    const auto part = [&](const N64Material& material, u32 vertices, u32 indices, u32 indexCount) {
        if (material.cull == N64_CULL_BOTH) {
            return true;
        }
        if (!w_->room(kSurfaceRoom + kGroupRoom)) {
            count_.overflow = true;
            return false;
        }
        n64Material(*e.bank, material, *e.state, e.image);
        n64Vertices(vertices, material.flags & (e.state->unlit ? N64_REFLECT : N64_LIT | N64_REFLECT));
        if (!ready) {
            palette(m, count);
            ready = true;
        }
        indexed(indices, indexCount, false);
        return true;
    };
    if (!e.list) {
        const u32 vertices = device::physical(e.vertices),
                  indices = device::physical(e.indices ? e.indices : fixed_.quads);
        if (vertices >= kVideoMemory && indices >= kVideoMemory) {
            part(*e.material, vertices, indices, e.count);
        }
        return;
    }
    const u32 vertices = device::physical(e.bank->vertices + e.list->firstVertex);
    const u32 indices = device::physical(e.bank->indices);
    for (unsigned p = 0; p < e.list->partCount; ++p) {
        const N64Part& one = e.list->parts[p];
        if (one.material && !part(*one.material, vertices, indices + 2 * one.firstIndex, one.indexCount)) {
            return;
        }
    }
}

} // namespace citrogx
