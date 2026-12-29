// Native N64 models: lists with complete combiners, one light, reflections and fog of the depth.
#include "painter_parts.hpp"
#include "record_parts.hpp"
#include "matrix.hpp"
#include "citrogx/hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace citrogx {
namespace {

using namespace native;

// A decal is nearer by this part of its distance. Coplanar triangles need less than 1 / 10,000.
constexpr float kDecal = 0.002f;
// Coverage of the N64 keeps texels with an alpha above 0.3 at the edges.
constexpr u32 kEdge = alphaWord(Compare::Greater, 77);

struct Mode {
    PixelState pixel;
    u32 access; // Color read, color write, depth read and depth write masks in byte order.
    float bias;
};
constexpr Mode modeOf(hand::Blend blend, hand::Depth depth, u32 alphaTest, float bias) {
    const PixelState p = hand::pixels(blend, depth, Cull::None, alphaTest);
    const bool opaque = blend.source == Factor::One && blend.destination == Factor::Zero;
    const u32 tests = depth.writes || depth.compare != Compare::Always ? 3u << 16 : 0u;
    return {p, (opaque ? 0u : 15u) | 15u << 8 | tests | (depth.writes ? 3u << 24 : 0u), bias};
}
constexpr u32 kAll = alphaWord(Compare::Always, 0), kSome = alphaWord(Compare::Greater, 0);
constexpr Mode kModes[N64_MODES]{
    modeOf(hand::Opaque, hand::NoDepth, kAll, 0),
    modeOf(hand::Opaque, hand::NoDepth, kEdge, 0),
    modeOf(hand::Over, hand::NoDepth, kAll, 0),
    modeOf(hand::Opaque, hand::DepthWritten, kAll, 0),
    modeOf(hand::Opaque, hand::DepthTested, kAll, kDecal),
    modeOf(hand::Opaque, hand::DepthWritten, kEdge, 0),
    modeOf(hand::Over, hand::DepthTested, kAll, 0),
    modeOf(hand::Over, hand::DepthTested, kAll, kDecal),
    modeOf(hand::Over, hand::DepthWritten, kAll, 0),
    modeOf(hand::Over, hand::DepthTested, kSome, 0),
};

const N64Pack* gPack;
N64Tables gTables;
const Image* gImages;

u32 rgba(const std::uint8_t (&c)[4]) {
    return u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16 | u32(c[3]) << 24;
}
const std::uint8_t* packBytes() {
    return reinterpret_cast<const std::uint8_t*>(gPack);
}

} // namespace

// ---- Record ----

namespace n64 {

bool use(const N64Pack* pack, const N64Tables& tables) {
    gPack = nullptr;
    gImages = nullptr;
    if (!pack || reinterpret_cast<std::uintptr_t>(pack) % kGpuAlign || pack->magic != N64_PACK_MAGIC ||
        pack->version != N64_PACK_VERSION || pack->key != tables.key || !tables.combiners ||
        tables.combinerCount > 256) {
        return false;
    }
    const auto inside = [&](std::uint64_t start, std::uint64_t count, unsigned size, unsigned align) {
        return start % align == 0 && start + count * size <= pack->size;
    };
    if (!inside(pack->imageStart, pack->imageCount, sizeof(Image), 4) ||
        !inside(pack->vertexStart, pack->vertexCount, sizeof(N64Vertex), 16) ||
        !inside(pack->indexStart, pack->indexCount, 2, 2)) {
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
    }
    gPack = pack;
    gTables = tables;
    gImages = images;
    fileLoaded(pack, pack->size);
    return true;
}

const Image* image(std::uint32_t number) {
    return gPack && number < gPack->imageCount ? gImages + number : nullptr;
}

const std::uint16_t* indices(const N64List& list) {
    return gPack && list.flags & N64_LOOSE
               ? reinterpret_cast<const std::uint16_t*>(packBytes() + gPack->indexStart) +
                     list.parts[0].firstIndex
               : nullptr;
}

static const N64State* kept(const N64State& state) {
    static const N64State* last;
    static unsigned lastStep = ~0u;
    if (last && lastStep == step() && !std::memcmp(last, &state, sizeof state)) {
        return last;
    }
    auto* copy = keep<N64State>();
    if (copy) {
        *copy = state;
        last = copy, lastStep = step();
    }
    return copy;
}

void draw(const N64List& list, const Pose* pose, const N64State& state) {
    if (!gPack || !pose || !pose->now || !list.partCount) {
        return;
    }
    const N64State* s = kept(state);
    auto* e = s ? openRecord().add<N64Entry>(Kind::N64) : nullptr;
    if (e) {
        *e = {{e->next, e->kind}, s, pose, &list, nullptr, nullptr, nullptr, 0};
    }
}

void draw(const N64Material& material, const Pose* pose, const N64State& state,
          const N64Vertex* vertices, const std::uint16_t* indices, unsigned count) {
    if (!gPack || !pose || !pose->now || !vertices || !indices || !count || count % 3) {
        return;
    }
    const N64State* s = kept(state);
    auto* e = s ? openRecord().add<N64Entry>(Kind::N64) : nullptr;
    if (e) {
        *e = {{e->next, e->kind}, s, pose, nullptr, &material, vertices, indices, count};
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

void Painter::n64Image(const N64Material& m) {
    const Image* t = m.image < gPack->imageCount ? gImages + m.image : nullptr;
    if (t) {
        static constexpr u32 wrap[4]{0, 2, 3, 0}; // Edge, repeat, mirror
        const u32 smooth = m.flags & N64_POINTS ? 0u : 6u;
        const u32 v[6]{
            0,
            1u << (16 + t->widthLog2) | 1u << t->heightLog2,
            smooth | wrap[m.wrapT & 3] << 8 | wrap[m.wrapS & 3] << 12,
            0,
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

void Painter::n64Material(const N64Material& m, const N64State& s) {
    if (&m == n64Material_ && &s == n64State_) {
        return;
    }
    n64Material_ = &m;
    n64State_ = &s;
    last_ = nullptr; // The next surface sends its state again.

    const unsigned number = m.mode < N64_MODES ? m.mode : s.mode < N64_MODES ? s.mode : 0u;
    const Mode& mode = kModes[number];
    if (mode.access != access_) {
        access_ = mode.access;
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
    set(reg::AlphaTest, mode.pixel.alphaTest, alphaTest_);
    set(reg::DepthColorMask, mode.pixel.depth, depth_);
    set(reg::BlendFunction, mode.pixel.blend, blend_);
    set(reg::LogicOperation, mode.pixel.logic, logic_);
    set(reg::ColorOperation, mode.pixel.operation, operation_, 7);
    depthBias(mode.bias);

    n64Image(m);
    const float coordinates[1][4]{{m.uv[0], m.uv[1], m.uv[2], m.uv[3]}};
    uniforms(R_Texture, 1, coordinates);

    const N64Combiner& c = gTables.combiners[std::min<u32>(m.combiner, gTables.combinerCount - 1)];
    if (combiner_ != m.combiner) {
        combiner_ = m.combiner;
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
        const u32 color = (value(c.color[i]) & 0xFFFFFF) | (value(c.alpha[i]) & 0xFF000000);
        if (!(constantMask_ >> i & 1) || constants_[i] != color) {
            constantMask_ |= 1u << i;
            constants_[i] = color;
            w_->one(reg::kStage[i] + 3, color);
        }
    }

    u32 flags = m.flags & (N64_LIT | N64_REFLECT | N64_FOGGED);
    if (flags & (N64_LIT | N64_REFLECT)) {
        flags |= 8;
    }
    if (flags & N64_LIT) {
        const bool own = m.flags & N64_OWN_LIGHT;
        const auto& ambient = own ? m.ambient : s.ambient;
        const auto& light = own ? m.light : s.light;
        const auto& way = own ? m.direction : s.direction;
        const float x = way[0], y = way[1], z = way[2], length = x * x + y * y + z * z;
        const float by = length > 0 ? 1 / std::sqrt(length) : 0.f;
        constexpr float part = 1 / 255.f;
        const float rows[3][4]{{ambient[0] * part, ambient[1] * part, ambient[2] * part, 0},
                               {x * by, y * by, z * by, 0},
                               {light[0] * part, light[1] * part, light[2] * part, 0}};
        static_assert(R_LightPlace0 == R_Ambient + 1 && R_LightColor0 == R_Ambient + 2);
        uniforms(R_Ambient, 3, rows);
    }
    if (flags & N64_FOGGED) {
        const bool own = m.flags & N64_OWN_FOG;
        const float row[1][4]{{own ? m.fogScale : s.fogScale, own ? m.fogStart : s.fogStart, 0, 0}};
        uniforms(R_Fog, 1, row);
    }
    set(reg::VertexEntry, fixed_.entry[0], entry_);
    set(reg::Bools, 0x7FFF0000 | flags, bools_);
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
    if (cellX_ >= 0 || !gPack) {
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
        n64Material(material, *e.state);
        n64Vertices(vertices, material.flags & (N64_LIT | N64_REFLECT));
        if (!ready) {
            palette(m, count);
            ready = true;
        }
        indexed(indices, indexCount, false);
        return true;
    };
    if (!e.list) {
        const u32 vertices = device::physical(e.vertices), indices = device::physical(e.indices);
        if (vertices >= kVideoMemory && indices >= kVideoMemory) {
            part(*e.material, vertices, indices, e.count);
        }
        return;
    }
    const u32 base = device::physical(packBytes());
    const u32 vertices = base + gPack->vertexStart + e.list->firstVertex * u32(sizeof(N64Vertex));
    const u32 indices = base + gPack->indexStart;
    for (unsigned p = 0; p < e.list->partCount; ++p) {
        const N64Part& one = e.list->parts[p];
        if (one.material && !part(*one.material, vertices, indices + 2 * one.firstIndex, one.indexCount)) {
            return;
        }
    }
}

} // namespace citrogx
