#include "sound_numbers.hpp"
#include "painter.hpp"
#include "veiling.hpp"
#include "render/fog_mix.hpp"
#include "render/shadow_atlas.hpp"
#include "render/shadow_bounds.hpp"
#include "matrix.hpp"
#include "front_product.hpp"
#include "render/mip_range.hpp"
#include "face_visibility.hpp"
#include "render/hand.hpp"
#include "render/lamp.hpp"
#include "render/alpha_mask.hpp"
#include "render/painted_mix.hpp"
#include "render/room_normals.hpp"

#include <iterator>
#include <algorithm>
#include <array>
#include <cstdio>

namespace render {
extern unsigned gCrooked;            // Images left out
extern volatile bool gBlendLevels;   // For comparisons
extern unsigned gHdTry, gHdDynamic[20];
#ifdef WW_PAINTER_OLD
#define gHdTry 0u
#endif
namespace {
#include "scene_paths.inc"

using namespace native;

// Constants of the vertex program (scene.v.pica).
enum Row : unsigned {
    R_Palette = 0, R_Projection = 60, R_Texture = 64, R_Fog = 73, R_Low, R_Slope, R_MaterialFixed, R_MaterialVertex, R_Ambient,
    R_LightPlace0, R_LightColor0, R_LightPlace1, R_LightColor1, R_Pick, R_Movement = R_Pick + 4, R_Around
};
enum Switch : u32 { S_Lit = 1, S_SecondLight = 2, S_Picks = 4, S_FogInAlpha = 8, S_Normals = 16, S_Stretched = 32, S_Unit0 = 64,
    S_Room = 0x8000 }; // Not one of the GPU's: b15 is its own. The program looks at R_Around's first w
enum HandSwitch : u32 { H_Behind = 1, H_More = 2 }; // Of hand.v.pica

constexpr u32 kVideoMemory = 0x18000000; // Vertex and index places count from here

constexpr auto kShare = [] {         // n / 255
    std::array<float, 256> t{};
    for (unsigned i = 0; i < 256; ++i) t[i] = float(i) / 255.f;
    return t;
}();
constexpr u32 word(const std::uint8_t* c) { return u32(c[0]) | u32(c[1]) << 8 | u32(c[2]) << 16 | u32(c[3]) << 24; }

// A stage that hands on what the stage before it made.
constexpr u32 kIdle[5]{0x000F000F, 0, 0, 0xFFFFFFFF, 0};

// Lets a stage read the red of a grey image where the look asks for the image's alpha: a grey image has no alpha of
// its own here, on the disc the two are the same.
u32 greyOperand(u32 source, u32 operand, unsigned greyUnits) {
    for (unsigned k = 0; k < 3; ++k) {
        const u32 color = source >> 4 * k & 15, alpha = source >> (16 + 4 * k) & 15;
        if (color >= 3 && color <= 5 && greyUnits >> (color - 3) & 1) {
            const u32 o = operand >> 4 * k & 15;
            if (o == 2 || o == 3) operand += 2u << 4 * k;                  // Alpha to red
        }
        if (alpha >= 3 && alpha <= 5 && greyUnits >> (alpha - 3) & 1) {
            const u32 o = operand >> (12 + 4 * k) & 15;
            if (o < 2) operand += 2u << (12 + 4 * k);
        }
    }
    return operand;
}

// Whether a matrix changes the angles between directions, so that normals need the matrix of its cofactors. Within
// half a degree the two agree.
bool uneven(const Matrix& a) {
    const auto& m = a.m;
    const auto dot = [&](int i, int j) { return m[0][i] * m[0][j] + m[1][i] * m[1][j] + m[2][i] * m[2][j]; };
    const float x = dot(0, 0), y = dot(1, 1), z = dot(2, 2);
    const float most = std::max(x, std::max(y, z)), least = std::min(x, std::min(y, z));
    const float slack = 0.01f * most;
    return most > 1.02f * least || std::fabs(dot(0, 1)) > slack || std::fabs(dot(1, 2)) > slack || std::fabs(dot(0, 2)) > slack;
}

// Turns a matrix in front of the eye so that its shape faces the eye (kind 1) or turns about its own y axis to it (2).
void faceEye(unsigned kind, Matrix& a) {
    auto& m = a.m;
    float size[3];
    for (int c = 0; c < 3; ++c) size[c] = std::sqrt(m[0][c] * m[0][c] + m[1][c] * m[1][c] + m[2][c] * m[2][c]);
    float y[3]{0, 1, 0}, z[3]{0, 0, 1};
    if (kind == 2 && size[1] > 0) {
        for (int r = 0; r < 3; ++r) y[r] = m[r][1] / size[1];
        const float l = std::sqrt(y[1] * y[1] + y[2] * y[2]); // z is x cross y
        z[0] = 0, z[1] = l > 0 ? -y[2] / l : 0, z[2] = l > 0 ? y[1] / l : 1;
    }
    for (int r = 0; r < 3; ++r) m[r][0] = r ? 0 : size[0], m[r][1] = y[r] * size[1], m[r][2] = z[r] * size[2];
}

// Whether hand.v.pica can draw it.
bool plain(const Surface& s) {
    const Look& look = *s.look;
    if ((s.channel[0] | s.channel[1]) & ChannelLit || look.flags & LookFogInPrimary) return false;
    for (unsigned u = 0; u < 3; ++u) {
        if (look.unit[u] == U_None || look.unit[u] == U_FogRamp) continue;
        const Generator g = look.coordinate[u].generator;
        if (g == Generator::Position || g == Generator::Normal || g == Generator::Light) return false;
    }
    for (unsigned c = 0; c < 4; ++c)
        if (look.select[c] != c && look.select[c] != 4 && look.low[c] != look.high[c]) return false;
    return true;
}

// The least the GPU has to read and write of the picture for a surface, as four bytes: read colour, write colour,
// read depth, write depth. On the console this saved up to 0.8 ms a picture.
u32 accessOf(const Surface& s, bool shine) {
    const PixelState& p = s.pixel;
    const u32 color = p.depth >> 8 & 15;
    const bool changes = shine || (s.marks != Marks::None && s.marks != Marks::Where);
    const bool writes = p.depth & kWriteDepth || changes;
    const bool tests = ((p.depth & 1) && (p.depth >> 4 & 7) != u32(Compare::Always)) || s.marks != Marks::None;
    const auto reads = [](u32 equation, u32 source, u32 destination) {
        return equation >= 3 || destination || source == 4 || source == 5 || source == 8 || source == 9 || source == 14;
    };
    const u32 b = p.blend;
    const bool needs = color != 15 || !(p.operation & 0x100) || reads(b & 7, b >> 16 & 15, b >> 20 & 15) || reads(b >> 8 & 7, b >> 24 & 15, b >> 28);
    return (color ? (needs ? 15u : 0u) | 15u << 8 : 0u) | (writes || tests ? 3u << 16 : 0u) | (writes ? 3u << 24 : 0u);
}

// The marks as the PICA's stencil test: which places the shape is drawn at, and what becomes of the marks there where the
// depth test hides it and where it does not.
struct MarkWords { u32 test, operation; };
constexpr u32 kConstantColor = 10, kConstantAlpha = 12; // The blending unit's constant as a factor; one more: 1 less it
constexpr u32 kMixed = native::blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha);
constexpr u32 kGlowing = native::blendWord(Factor::SourceAlpha, Factor::One);
constexpr u32 kSparks = native::blendWord(Factor::OneMinusDestination, Factor::One); // Particles that do (JPAPen::surface)
// Light over an image that is already there, once and twice; its alpha is the light's own.
constexpr u32 kTimes = native::blendWord(Factor::Zero, Factor::Source, Factor::One, Factor::Zero);
constexpr u32 kTwice = native::blendWord(Factor::Destination, Factor::Source, Factor::One, Factor::Zero);
// What lies over a lit thing hides its light, too.
constexpr u32 kOver = native::blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha, Factor::Zero, Factor::OneMinusSourceAlpha);

// The Wii U mixes what one can see through as light, the PICA as colours: a tenth of white over black is a third of white
// there, and half of black over white leaves seven tenths of it. The nearest to it here is an alpha a that goes by how
// bright the pixel is, from a a over what is dark to a (2 - a): a (a + 2 green (1 - a)). Mist, beams, the light of exits,
// snow and foam need more, painted shadows, soot and dark water less. Two stages, which cost nothing on the PICA.
void inLight(Look& l) {
    const unsigned last = l.stageCount - 1u;
    l.bufferUpdate |= u8(0x10u << last);                      // What comes out of the material: its alpha is kept
    LookStage& part = l.stage[l.stageCount++];
    part = {};
    part.source = 15 | (14u | 15u << 4 | 15u << 8) << 16;     // The colour stays; from green to a half, by the alpha
    part.operand = 4u << 16;
    part.combiner = 4u << 16;
    part.constant[3] = P_Eighth + 4;
    LookStage& share = l.stage[l.stageCount++];
    share = {};
    share.source = 15 | (15u | 13u << 4) << 16;               // Twice that times the alpha
    share.combiner = 1u << 16;
    share.scale = 1u << 16;
}

// Light that is added to the picture. The root of a sum of light is less than the sum of the roots: an emblem on a floor was
// far too bright. The nearest to it is 1 - (1 - colour)(1 - picture), with the root of the alpha, here a (2 - a), in the
// colour already.
constexpr u32 kAdded = native::blendWord(Factor::OneMinusDestination, Factor::One, Factor::SourceAlpha, Factor::One);
void addLight(Look& l) {
    LookStage& root = l.stage[l.stageCount++];
    root = {};
    root.source = 15 | (15u | 15u << 4 | 15u << 8) << 16;     // Alpha times (1 - alpha), and the alpha
    root.operand = 1u << 16;
    root.combiner = 8u << 16;
    LookStage& part = l.stage[l.stageCount++];
    part = {};
    part.source = 15 | 15u << 4 | 15u << 16;                  // The colour times that
    part.operand = 2u << 4;
    part.combiner = 1;
}

// Images of one colour, smoke, mist, beams, foam, hold light on the Wii U and not a colour: a quarter is half as bright as
// white. Here they need their root, x (2 - x), one stage more. Where such an image chooses between two colours only if one is
// much darker: between two of the same brightness the light goes as evenly as the colour.
bool grey(const Image* t) {
    return t && (t->format == PixelFormat::LA8 || t->format == PixelFormat::L8 || t->format == PixelFormat::LA4 || t->format == PixelFormat::L4);
}
void rootOfImage(Look& l, const Surface& s, const u8* v) {
    if (!l.stageCount || l.stageCount > 3) return;
    static constexpr u8 used[]{1, 2, 2, 2, 3, 2, 2, 2, 3, 3};
    LookStage& first = l.stage[0];
    const unsigned how = first.combiner & 15, sources = how < std::size(used) ? used[how] : 0;
    int unit = -1;
    bool alpha = false;
    unsigned greys = 0, others = 0, where = 0;
    for (unsigned i = 0; i < sources; ++i) {
        const u32 from = first.source >> 4 * i & 15, by = first.operand >> 4 * i & 15;
        if (from >= 3 && from <= 5) {
            const unsigned u = from - 3;
            // The alpha of any image is a number, too
            if (l.unit[u] >= U_FogRamp || by > 2 || by == 1 || !(by == 2 || grey(s.image[u]))) return;
            greys += unit != int(u), unit = int(u), where = i, alpha = by == 2;
        } else others += !(from == 14 && by == 2); // The alpha of a constant is a number
    }
    if (!greys) return;
    if (how == 4 && where == 2) {
        const auto light = [&](unsigned i) {
            const u32 from = first.source >> 4 * i & 15;
            const std::uint8_t* const which = from == 14 ? first.constant : !from ? l.high : nullptr;
            return which ? .3f * kShare[v[which[0]]] + .5f * kShare[v[which[1]]] + .2f * kShare[v[which[2]]] : 1.f;
        };
        const float a = light(0), b = light(1);
        if (std::min(a, b) > .5f * std::max(a, b)) return;
    }
    const bool before = greys == 1 && others; // Else the colours of stage 0 are nothing but images
    if (!before && others) return;
    const unsigned at = before ? 0 : 1;
    const u8 buffer = l.bufferUpdate;
    if (buffer) {
        const unsigned kept = (1u << at) - 1;
        const auto moved = [&](unsigned b) { return (b & kept) | (b & ~kept) << 1; };
        if (moved(buffer & 15) > 15 || moved(buffer >> 4) > 15) return;
        l.bufferUpdate = u8(moved(buffer & 15) | moved(buffer >> 4) << 4);
    }
    for (unsigned i = l.stageCount++; i > at; --i) l.stage[i] = l.stage[i - 1];
    LookStage& root = l.stage[at];
    root = {};
    const u32 from = before ? 3u + unsigned(unit) : 15u;
    root.source = (from | from << 4 | from << 8) | from << 16;
    root.operand = before && alpha ? 2u | 3u << 4 | 2u << 8 : 1u << 4;
    root.combiner = 8;
    // A share of light as a number, too: half of it is three quarters of the colour. The dust in the beams was too dark.
    for (unsigned i = 1; i < l.stageCount; ++i) {
        LookStage& part = l.stage[i];
        if ((part.combiner & 15) != 1) continue;
        for (unsigned k = 0; k < 2; ++k)
            if ((part.source >> 4 * k & 15) == 14 && (part.operand >> 4 * k & 15) == 2 && part.constant[3] >= P_Eighth && part.constant[3] < P_Eighth + 8) {
                static constexpr u8 light[]{0, 3, 4, 5, 6, 6, 7, 8, 8}; // Eighths; one is all of it
                const unsigned n = part.constant[3] - P_Eighth;
                part.constant[3] = u8(P_Eighth + std::min<unsigned>(light[n], 7));
            }
    }
    if (!before) return;
    LookStage& next = l.stage[1];
    for (unsigned i = 0; i < sources; ++i)
        if ((next.source >> 4 * i & 15) == from) next.source |= 15u << 4 * i, next.operand &= ~(15u << 4 * i);
}

// How bright something is that shines by itself: the strongest of its colours, times what an image leaves of it.
void ownColour(const Look& l, const u8* v, float* own) {
    int most[3]{-1, -1, -1};
    for (unsigned i = 0; i < l.stageCount; ++i)
        for (unsigned shift = 0; shift < 12; shift += 4) {
            const u32 from = l.stage[i].source >> shift & 15;
            const std::uint8_t* const which = from == 14 ? l.stage[i].constant : !from ? l.high : nullptr;
            if (!which || (which[0] >= P_Fog && which[0] < P_Fog + 4)) continue;
            for (unsigned c = 0; c < 3; ++c) most[c] = std::max(most[c], int(v[which[c]]));
        }
    for (unsigned c = 0; c < 3; ++c) own[c] = std::max(.8f * (most[0] < 0 ? 1.f : float(most[c]) / 255), .03f);
}

// A stage multiplies the colour by the alpha that is with it: there is nothing but black where an image has none.
bool masked(const Look& l) {
    for (unsigned i = 1; i < l.stageCount; ++i)
        if ((l.stage[i].source & 0xFF) == 0xFF && (l.stage[i].operand & 0xFF) == 0x20 && (l.stage[i].combiner & 15) == 1) return true;
    return false;
}

// The marks of what shines by itself, and of persons and things, which have no dark corners. The others are the game's.
constexpr u32 kShines = 128, kPerson = 64, kCounted = 63;
MarkWords marksOf(const Surface& s) {
    enum : u32 { Stay = 0, Zero = 1, Replace = 2, More = 3, Less = 4 };
    const auto words = [](Compare at, u32 bits, u32 value, u32 hidden, u32 seen) {
        return MarkWords{1u | u32(at) << 4 | bits << 8 | value << 16 | bits << 24, hidden << 4 | seen << 8};
    };
    const u32 bit = 1u << (s.mark & 7);
    switch (s.marks) {
    case Marks::Count: return words(Compare::Always, kCounted, 0, Stay, More);
    case Marks::Uncount: return words(Compare::NotEqual, kCounted, 0, Less, Less);
    case Marks::Set: return words(Compare::Always, bit, bit, Stay, Replace);
    case Marks::Unset: return words(Compare::Always, bit, 0, Stay, Zero);
    case Marks::Clear: return words(Compare::NotEqual, bit, 0, Zero, Zero);
    case Marks::Where: return words(Compare::NotEqual, kCounted, 0, Stay, Stay);
    case Marks::Outside: {
        MarkWords w = words(Compare::Equal, bit, 0, Zero, Zero);
        w.operation |= Zero;
        return w;
    }
    case Marks::Number: return words(Compare::Always, 255, s.mark, Stay, Replace);
    default: return {0, 0};
    }
}

} // namespace

extern Unsound gUnsound;
namespace {
inline bool beyond(float f) { return (std::bit_cast<u32>(f) & 0x7FFFFFFF) >= 0x5E800000; } // 2 to the power of 62; no numbers, too

// Every place and coordinate of a shape made by hand.
bool sound(const BatchEntry& e) {
    const unsigned colour = e.flags & ShapeColor ? 1 : 0, words = e.stride / 4 - colour;
    const u32 count = e.indices ? usables::highest(e.indices, e.count) + 1 : e.count;
    const auto all = [&]<class V>(const V* v) { return e.flags == V::kFlags && e.stride == sizeof(V) && usables::usable(v, count); };
    if (all(static_cast<const Vertex*>(e.vertices)) || all(static_cast<const MovingVertex*>(e.vertices)) ||
        all(static_cast<const MovingVertex2*>(e.vertices)) || all(static_cast<const PlainVertex*>(e.vertices))) return true;
    // Another kind, or one to report
    const u32* v = static_cast<const u32*>(e.vertices);
    for (u32 i = 0; i < count; ++i, v += e.stride / 4) {
        u32 most = 0;
        __builtin_prefetch(v + 24);  // Nobody on this core has read them yet
        for (unsigned w = 0; w < 3; ++w) most = std::max(most, v[w] & 0x7FFFFFFF);
        // Behind the place lie shorts, a normal or a movement, then the images' coordinates.
        for (unsigned w = !(e.flags & ShapeTexture0Float) ? words : e.flags & (ShapeNormal | ShapeSkin | ShapeMovement) ? 5 : 3; w < words; ++w) most = std::max(most, v[w] & 0x7FFFFFFF);
        if (most < 0x5E800000) continue;
        const native::Image* const image = e.surface->image[0];
        const float* const at = e.pose->now[0].m[0];
        gUnsound = {gUnsound.batches + 1, gUnsound.matrices, u16(image ? image->width : 0), u16(image ? image->height : 0), e.flags, i, {at[3], at[7], at[11]}};
        return false;
    }
    return true;
}
} // namespace

#ifndef WW_PAINTER_OLD
Unsound gUnsound;
Unsound unsoundThings() { return gUnsound; }
unsigned gCrooked;
volatile bool gBlendLevels;
unsigned crookedImages() { return gCrooked; }
unsigned gHdTry, gHdSun[8];
unsigned gHdDynamic[20];
void blendLevels(bool on) { gBlendLevels = on; }
#endif

// Everything the PICA remembers is written at the start of every picture, so that nothing depends on the picture
// before it or on another program (the HOME menu, an applet) that had the GPU in between.
void Painter::start() {
    Words& w = *w_;
    cellX_ = -1;
    uniformMask_ = otherMask_ = 0;
    activeStages_ = 6;
    rigidViews_ = 0;
    target(device::screen());
    w.one(reg::DepthFormat, 3);      // 24 bits, and 8 of stencil
    w.one(reg::PictureBlock32, 0);
    const u32 access[4]{15, 15, 3, 3};
    w.run(reg::ColorRead, access, 4);
    access_ = 0x03030F0F;

    // Depth: 1 at the near plane, 0 at the far one.
    const u32 depthMap[2]{float24(-1), 0};
    w.one(reg::DepthMapEnable, 1);
    w.run(reg::DepthMapScale, depthMap, 2);
    const u32 tests[4]{alphaTest_ = 0x10, marks_ = 0, markOperation_ = 0, depth_ = kWriteColor | kWriteAlpha};
    w.run(reg::AlphaTest, tests, 4);
    w.one(reg::FaceCulling, cull_ = 0);
    w.one(reg::GasDepthFunction, 0, 8);
    w.one(reg::BlendColor, 0);
    w.one(reg::BlendFunction, blend_ = kNoBlend);
    w.one(reg::LogicOperation, logic_ = 0);
    w.one(reg::ColorOperation, operation_ = kBlending, 7);
    w.one(reg::FragmentShadow, 0x3C00);
    w.one(reg::EarlyDepthTest1, 0, 1);
    w.one(reg::EarlyDepthTest2, early_ = 0);
    w.one(reg::EarlyDepthFunction, 0, 1);
    w.one(reg::EarlyDepthData, 0, 7);
    w.one(reg::ClipPlane, 0);
    w.one(reg::ScissorMode, 0);
    w.one(reg::LightingEnable0, 0);
    w.one(reg::LightingEnable1, 1);
    w.one(reg::FogColor, 0);
    w.one(reg::Unit0Shadow, 1);

    const auto& code = hdCode_ ? fixed_.hdProgram[hdCode_ - 1] : fixed_.program;
    w.copy(code.data(),code.size());

    // Vertices: always the same five attributes. What a mesh does not have comes from these fixed values.
    static constexpr u32 none[36]{};
    w.one(reg::VertexBase, kVideoMemory >> 3);
    w.run(reg::VertexBuffer0, none, 36);
    w.one(reg::VertexInput, 0xA0000000 | 4, 0xB);
    w.one(reg::AttributeCount, 4);
    const u32 order[2]{0x43210, 0};
    w.run(reg::VertexPermutation, order, 2);
    constants(0x1E);

    for (auto& s : stage_) std::fill(std::begin(s), std::end(s), kUnknown);
    for (auto& u : unit_) std::fill(std::begin(u), std::end(u), kUnknown);
    units_ = bools_ = buffer_ = bufferColor_ = format_ = entry_ = kUnknown;
    last_ = nullptr;
    motion_ = -1;
    motion(false);
    w.one(reg::UnitConfig, 1u << 16, 4); // Empties the texture cache: an address can hold another image than last time
}

// The lists do not hold the same any more: whatever comes next is written again.
void Painter::forget() {
    uniformMask_ = otherMask_ = 0;
    activeStages_ = 6;
    rigidViews_ = 0;
    for (auto& s : stage_) std::fill(std::begin(s), std::end(s), kUnknown);
    for (auto& u : unit_) std::fill(std::begin(u), std::end(u), kUnknown);
    units_ = bools_ = buffer_ = bufferColor_ = format_ = entry_ = kUnknown;
    alphaTest_ = operation_ = blend_ = logic_ = depth_ = cull_ = marks_ = markOperation_ = access_ = early_ = kUnknown;
    last_ = nullptr;
    motion_ = -1;
}

// What a mesh does not have: no normal and the first matrix, no coordinates, white. A bit for each slot.
void Painter::constants(u32 slots) {
    static constexpr auto packed = [](float first, float last) {
        const u32 x = float24(first), a = float24(last);
        return std::array<u32, 3>{a << 8 | x >> 16, x << 16 | x >> 8, x << 24 | x};
    };
    static constexpr auto values = std::array{packed(0, 0), packed(0, 1), packed(0, 1), packed(255, 255)};
    for (unsigned n = 1; n < 5; ++n) {
        if (!(slots >> n & 1)) continue;
        w_->one(reg::FixedIndex, n);
        w_->run(reg::FixedData, values[n - 1].data(), 3);
    }
}

void Painter::target(const device::Target& t) {
    Words& w = *w_;
    w.one(reg::PictureInvalidate, 1);
    const u32 size = 0x01000000 | u32(t.height - 1) << 12 | t.width;
    const u32 place[3]{t.depth >> 3, t.color >> 3, size};
    w.run(reg::DepthPlace, place, 3);
    w.one(reg::RenderSize, size);
    w.one(reg::ColorFormat, t.format);
}

void Painter::moment(Moment& m, const Eye& e, float previous) {
    const auto (*p)[4] = e.projection;
    float between[4][4];
    m.view = e.view;
    m.half = kUnit;
    m.previous = previous;
    m.moving = previous != 0 && e.moves && !e.flat;
    m.vertexPart = m.moving || (previous != 0 && e.flat) ? -previous / kMovementOne : 0.f;
    const bool invertible = inverse(e.view, m.back);
    if (!invertible) m.back = kUnit;
    // The near shadow map bakes its orthographic scale into its view.
    // Normalizing it like a camera on the intermediate frame changes its
    // footprint from twice the close radius to 2. Interpolate poses, never the light grid.
    if (m.moving && !closing_) {
        if (invertible) m.view = viewAt(e.before, e.view, m.back, previous);
        m.half = product(m.view, m.back);
        if (!inverse(m.view, m.back)) m.back = kUnit;
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) between[r][c] = previous == .5f ?
                (e.projection[r][c] + e.projectionBefore[r][c]) * .5f :
                e.projection[r][c]*(1.f-previous) + e.projectionBefore[r][c]*previous;
        p = between;
    }
    std::memcpy(m.projection, p, sizeof m.projection);
    m.frustum.set(m.projection);
}

void Painter::eye(const Eye& e) {
    moment(moment_[0], e, cellX_ < 0 || closing_ ? previous_[0] : 0.f);
    moments_ = other_ && moment_[0].moving ? 2 : 1;
    if (moments_ == 2) moment(moment_[1], e, previous_[1]);
    veiled_ = veils_ && veils_[0] && veils_[1] && cellX_ < 0 && !closing_ && !e.flat && !std::memcmp(&e.view, &veils_[0]->view(), sizeof e.view);
#ifdef CITROGX_HD_CHECK_PAIRS
    if (check == Check::Everything) veiled_ = false;
#endif
    sameProjection_ = moments_ == 1 ||
        !std::memcmp(moment_[0].projection, moment_[1].projection, sizeof(moment_[0].projection));
    canCullFaces_=faceCulling_ && cellX_<0 && hd_.reach>0 && !e.flat;
    for (unsigned k=0;k<moments_ && canCullFaces_;++k)
        canCullFaces_=visibility::perspective(moment_[k].view,moment_[k].projection);
    motion_ = -1;                    // The vertices' part may be another
    sendProjection();
    stamp_ = ++gPoseStamp;           // What was made in front of the eye before is worth nothing now
    used_ = 0;
    last_ = nullptr;                 // Lights are measured in front of the eye
    if (hd_.reach > 0 && (cellX_ < 0 || closing_))
        for (unsigned n = 0; n < moments_; ++n) {
            for (shadow::Map* m : level_)
                if (m && m->known) m->front[n] = product(m->look, moment_[n].back);
            if (close_.known) close_.front[n] = product(close_.look, moment_[n].back);
        }
}

// Adjacent materials frequently share the projection, fog and texture transforms.
// A new upload costs one row in headers. Only span gaps of one unchanged
// row. The journal is reset on every picture, including after HOME.
// `others`: the values for the other list, where they are not the same.
void Painter::uniforms(unsigned first, unsigned count, const float (*values)[4], const float (*others)[4]) {
    static_assert(R_Around + 3 - R_Projection <= sizeof(uniforms_) / sizeof(uniforms_[0]));
    constexpr std::size_t kRow = sizeof uniforms_[0];
    const unsigned offset = first - R_Projection;
    u32 dirty = 0, apart = 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned index = offset + i;
        const u32 bit = 1u << index;
        const bool two = others && !sameRow(values[i], others[i]);
        if (two) apart |= 1u << i;
        if ((uniformMask_ & bit) && two == bool(otherMask_ & bit) && sameRow(uniforms_[index], values[i]) &&
            (!two || sameRow(otherUniforms_[index], others[i]))) continue;
        uniformMask_ |= bit;
        std::memcpy(uniforms_[index], values[i], kRow);
        if (two) otherMask_ |= bit, std::memcpy(otherUniforms_[index], others[i], kRow);
        else otherMask_ &= ~bit;
        dirty |= 1u << i;
    }
    if (!dirty) return;
    u32 spans = dirty | ((dirty >> 1) & (dirty << 1));
    do {
        const unsigned start = std::countr_zero(spans);
        const unsigned rows = std::countr_one(spans >> start);
        const u32 range = (~0u >> (32 - rows)) << start;
        // An unchanged row in the middle can differ between the two lists.
        const bool own = apart & range;
        if (own) sync(), other_->rows(first + start, rows, others + start);
        w_->rows(first + start, rows, values + start);
        if (own) synced();
        spans &= ~range;
    } while (spans);
}

void Painter::sendProjection() {
    // The LCD stands on its side: its rows run up the picture, its columns from left to right.
    float turned[2][4][4];
    for (unsigned n = 0; n < moments_; ++n) {
        const auto& p = moment_[n].projection;
        std::memcpy(turned[n], p, sizeof p);
        if (cellX_ < 0)
            for (int c = 0; c < 4; ++c) turned[n][0][c] = p[1][c], turned[n][1][c] = -p[0][c];
    }
    uniforms(R_Projection, 4, turned[0], moments_ == 2 ? turned[1] : nullptr);
}

void Painter::motion(bool own) {
    // The same row also selects the fog curve. Shadow maps and the LCD
    // have different curves even when neither has moving vertices.
    const float bent = hd_.slowFog && cellX_ < 0 ? fogBend_ : 0.f;
    ownMotion_ = own;
    const int key = int(own) | int(64 * bent + .5f) << 1;
    if (key == motion_) return;
    motion_ = key;
    // Of a flat eye only this differs: its other list is at the step.
    const float otherPart = previous_[1] ? -previous_[1] / kMovementOne : 0.f;
    const float row[1][4]{{own ? moment_[0].vertexPart : 0.f, 1 - bent, bent, 0}}, still[1][4]{{otherPart, 1 - bent, bent, 0}};
    uniforms(R_Movement, 1, row, other_ && row[0][0] != 0 ? still : nullptr);
}

// Where a pose's matrix lies in a picture.
Matrix Painter::inWorld(const Pose& p, unsigned n, unsigned moment) const {
    return moment_[moment].moving && p.before ? poseAt(p.now[n], p.before[n], moment_[moment].previous) : p.now[n];
}
const Painter::Front* Painter::inFront(const Pose& p, unsigned n, Front& spare, u8& all) {
    if (p.stamp != stamp_) {
        p.stamp = stamp_;
        p.made = used_ + p.count <= kMade ? used_ : ~0u;
        if (p.made != ~0u) {
            std::memset(state_.data() + used_, 0, p.count);
            used_ += p.count;
        }
    }
    u8 none = 0;
    const bool kept = p.made != ~0u;
    Front& f = kept ? made_[p.made + n] : spare;
    u8& state = kept ? state_[p.made + n] : none;
    if (!state) {
        const bool stretched = p.even && !p.even[n];
        state = Made;
        for (unsigned k = 0; k < moments_; ++k) {
            const Moment& at = moment_[k];
            Matrix& m = f.m[k];
            const bool between = at.moving && p.before;
            if (p.eye) m = between ? poseAt(p.now[n], p.before[n], at.previous) : at.moving ? product(at.half, p.now[n]) : p.now[n];
            else if (!kHd && !between)
                frontProduct<false>(m,at.view,p.now[n],nullptr);
            else if (!kHd && between && at.previous==.5f)
                frontProduct<true>(m,at.view,p.now[n],p.before+n);
            else m = between ? product(at.view, poseAt(p.now[n], p.before[n], at.previous)) : product(at.view, p.now[n]);
            // Each value of the pose has a part in this row.
            if (beyond(m.m[0][0]) | beyond(m.m[0][1]) | beyond(m.m[0][2]) | beyond(m.m[0][3])) m = {}, ++gUnsound.matrices;
            if (stretched && !(state & Odd) && (p.bent || uneven(m))) state |= Odd;
        }
        // A camera turn usually changes the first coefficient, a pan the translation.
        if (moments_ == 2 && (bitsOf(f.m[0].m[0][0]) != bitsOf(f.m[1].m[0][0]) ||
                              bitsOf(f.m[0].m[0][3]) != bitsOf(f.m[1].m[0][3]) ||
                              (kHd ? std::memcmp(&f.m[0], &f.m[1], sizeof(Matrix)) != 0 : !sameRows(f.m[0].m, f.m[1].m)))) state |= Differs;
    }
    all |= state;
    return &f;
}

void Painter::window(float x, float y, float width, float height) {
    window_[0] = x, window_[1] = y, window_[2] = width, window_[3] = height;
    if (last_ && plain_) last_ = nullptr; // Its rows may hold the window
    const bool small = cellX_ >= 0;
    const float w = small ? width : height, h = small ? height : width;
    const u32 v[4]{float24(w / 2), float31(2 / w) << 1, float24(h / 2), float31(2 / h) << 1};
    w_->run(reg::ViewportWidth, v, 4);
    int left = int(device::kScreenHeight) - int(y + height), low = int(device::kScreenWidth) - int(x + width);
    if (small) left = cellX_ + int(x), low = cellY_ + int(kSilhouetteSize) - int(y + height);
    w_->one(reg::ViewportPlace, u32(low & 0x3FF) << 16 | u32(left & 0x3FF));
}

void Painter::clip(const ScissorEntry& e) {
    scissor_ = e;
    if (!e.width) {                  // Only what lies outside the whole target
        const device::Target& t = cellX_ < 0 ? device::screen() : device::silhouettes();
        const u32 none[3]{1, 0, u32(t.height - 1) << 16 | (t.width - 1u)};
        w_->run(reg::ScissorMode, none, 3);
        return;
    }
    unsigned left = device::kScreenHeight - unsigned(e.y + e.height), low = device::kScreenWidth - unsigned(e.x + e.width);
    unsigned across = unsigned(e.height), up = unsigned(e.width);
    if (cellX_ >= 0) {
        left = unsigned(cellX_ + e.x), low = unsigned(cellY_ + int(kSilhouetteSize) - e.y - e.height);
        across = unsigned(e.width), up = unsigned(e.height);
    }
    const u32 words[3]{3, low << 16 | left, (low + up - 1) << 16 | (left + across - 1)};
    w_->run(reg::ScissorMode, words, 3);
}

// Goes over to one of the small images, or back to the picture. Returns the entry to go on after.
const Entry* Painter::silhouette(const SilhouetteEntry& e) {
    Words& w = *w_;
    const bool small = e.number != kSilhouettes;
    if (small && !first_) {          // They are there already
        const Entry* last = &e;
        while (last->next && !(last->kind == Kind::Silhouette && static_cast<const SilhouetteEntry*>(last)->number == kSilhouettes)) last = last->next;
        return last;
    }
    if (small && cellX_ < 0) {
        std::copy(window_, window_ + 4, pictureWindow_), pictureScissor_ = scissor_;
        sync();                      // The other list has none of what follows
    }
    if (small != (cellX_ >= 0)) {
        w.one(reg::PictureFlush, 1);
        target(small ? device::silhouettes() : device::screen());
        if (!small) w.one(reg::UnitConfig, 1u << 16, 4); // The images changed under their address
        last_ = nullptr;
    }
    if (small) {
        const auto tile = atlas::tile(e.number);
        cellX_ = int(tile.x);
        cellY_ = int(tile.y + tile.h) - int(kSilhouetteSize);
        window(0, 0, float(tile.w), float(tile.h));
        ScissorEntry whole{};
        whole.width = tile.w;
        whole.height = tile.h;
        clip(whole);
    } else if (cellX_ >= 0) {
        cellX_ = -1;
        window(pictureWindow_[0], pictureWindow_[1], pictureWindow_[2], pictureWindow_[3]);
        clip(pictureScissor_);
        if (other_) synced(), forget();
    }
    return &e;
}

void Painter::pixels(const Surface& s) {
    if (seen_ < 255 && cellX_ < 0 && !casting_) {
        // Solid things, and leaves that mix only their edges, are mixed with what is behind them: with the blending unit's
        // constant colour, whose alpha has another use. The picture's own alpha is that of the one that is seen better.
        const u32 blend = s.pixel.blend, how = blend >> 16 & 255;
        if (how == kNoBlend >> 24 || (how == kMixed >> 24 && s.pixel.depth & kWriteDepth)) {
            Surface faint = s;
            const u32 shown = u32(blendHeld_ & 0xFF000000u) | seen_ * 0x010101u;
            if (shown != blendHeld_) w_->one(reg::BlendColor, blendHeld_ = shown);
            faint.pixel.blend = (seen_ < 128 ? 0x10000000u : blend & 0xFF000000u) | (kConstantColor | (kConstantColor + 1) << 4) << 16;
            const u8 seen = seen_;
            seen_ = 255;
            pixels(faint);
            seen_ = seen;
            return;
        }
    }
    const PixelState& p = s.pixel;
    // An equal-depth overlay and its opaque base share a read/write
    // framebuffer. Avoid flushing both caches at every weight change.
    const u32 access = blendWindow_ ? 0x03030F0Fu : cellX_ < 0 ? accessOf(s, shine_ != Shine::Keep) : 0x00000F0F; // There is no depth behind the small images
    if (access != access_) {
        access_ = access;
        const u32 v[4]{access & 255, access >> 8 & 255, access >> 16 & 255, access >> 24};
        w_->one(reg::PictureFlush, 1);
        w_->one(reg::PictureInvalidate, 1);
        w_->run(reg::ColorRead, v, 4);
    }
    // Its mark goes where the depth goes.
    const MarkWords marks = shine_ == Shine::Keep ? marksOf(s)
        : MarkWords{1u | u32(Compare::Always) << 4 | (kShines | kPerson) << 8 | (shine_ == Shine::Strong ? kShines | kPerson : shine_ == Shine::Set ? kShines : kPerson) << 16 | (kShines | kPerson) << 24,
                    (shine_ == Shine::Clear ? 1u : 2u) << 8};
    set(reg::StencilTest, marks.test, marks_);
    set(reg::StencilOperation, marks.operation, markOperation_);
    set(reg::FaceCulling, p.cull, cull_);
    set(reg::AlphaTest, p.alphaTest, alphaTest_);
    set(reg::DepthColorMask, p.depth, depth_);
    // Opaque draws clear screen alpha, but an outline stores coverage there.
    set(reg::BlendFunction, cellX_ >= 0 && p.blend == kCover ? kNoBlend : p.blend, blend_);
    set(reg::LogicOperation, p.logic, logic_);
    set(reg::ColorOperation, p.operation, operation_, 7);
}

void Painter::image(unsigned unit, const Image& t, unsigned kind, int detail) {
    static constexpr u32 wrap[4]{0, 2, 3, 0}; // Edge, repeat, mirror
    unsigned levels = lastMip(t,true);
    const u32 v[6]{
        0,
        1u << (16 + t.widthLog2) | 1u << t.heightLog2,
        u32(t.magFilter & 1) << 1 | u32(t.minFilter & 1) << 2 | (t.format == PixelFormat::ETC1 ? 1u << 5 : 0u) | wrap[t.wrapT & 3] << 8 | wrap[t.wrapS & 3] << 12 |
            (levels && t.minFilter >= 4 && (t.flags & ImageBlended || gBlendLevels) ? 1u << 24 : 0u) | kind << 28 | (kind == 2 ? 1u << 20 : 0u),
        (u32(std::clamp(int(t.levelBias) * 256 / 100 - detail, -4096, 4095)) & 0x1FFF) | levels << 16 | (std::min(levels,unsigned(t.minLevel / 8)) << 24),
        video_.image(reinterpret_cast<const u8*>(&t) + t.data, t.dataSize, native::bitsPerPixel(t.format) == 4) >> 3,
        u32(t.format),
    };
    u32* kept = unit_[unit];
    newImage_ |= v[4] != kept[4] || v[5] != kept[5];
    w_->changedFive(reg::kUnitBorder[unit], v, kept);
    set(reg::kUnitType[unit], v[5], kept[5]);
}

const Image& Painter::imageOf(const Surface& s, unsigned u, bool ramp) const {
    const Image* t = ramp ? (hd_.slowFog && cellX_ < 0 ? fixed_.slowRamp : fixed_.fogRamp) : s.image[u];
    if (t && t->flags & ImageFrame) return *(fixed_.sun && t->picture == u8(Copy::Depth) ? fixed_.picture : fixed_.copies)[t->picture];
    if (!t || !t->data) return *fixed_.white;
    // An address that is not a multiple of 128 stops the GPU for good, until the console is started again.
    if ((reinterpret_cast<std::uintptr_t>(t) + t->data) % native::kGpuAlign) {
        // Preserve the guard. Limit diagnostics to the first few distinct headers.
        static const Image* first[12]{};
        if (gCrooked < 5000 && std::find(std::begin(first), std::end(first), t) == std::end(first)) {
            auto* slot = std::find(std::begin(first), std::end(first), nullptr);
            if (slot != std::end(first)) {
                *slot = t;
                std::printf("unaligned image %p offset %ld: %ux%u format %u flags %u bytes %lu unit %u\n",
                            static_cast<const void*>(t), long(t->data), t->width, t->height,
                            unsigned(t->format), t->flags, (unsigned long)t->dataSize, u);
            }
        }
        ++gCrooked;
        return *fixed_.white;
    }
    return *t;
}

constexpr u8 kHueUnit = 0x41;        // In Look::unit: U_FogRamp, and across it the painted light's hue

// How far away something is for the fog. Towards the sides of the picture the GameCube stretched the distance by a
// table of factors, one for every 32 of its pixels from the middle. The game's table is two straight lines: 260 / 256,
// and from the second place on 240 / 256 and 10 / 256 more at each. By angles instead of pixels it holds for any
// shape of the picture: the tenth place was the edge of the 4:3 one.
void Painter::fog(const Surface& s, float* row, unsigned moment) const {
    const float by = fogStretch_ / (s.fogEnd - s.fogStart);
    row[0] = row[3] = -by;
    row[1] = -s.fogStart * by;
    if (!s.fogRound) return;
    row[0] *= 260.f / 256;
    row[2] = by * (100.f / 256) * (3.f / 4) * moment_[moment].projection[1][1];
    row[3] *= 240.f / 256;
}

// The HD mode's fog (fog_mix.hpp): which of its curves the next surface reads, and the fog's colour for it. How bright a
// thing is comes from its first image, which shows its part of the light, and that is between the sun's and the shade's.
// The mean colour of its first image that is one: a grey one says how two others are mixed, and the ramp from shade to light,
// which the light itself looks up, is red and green without any blue. Taken for the image it cost persons and things that
// have it first 0.7 of the blue of their shade.
u32 Painter::meanOf(const Surface& s) const {
    for (unsigned u = 0; u < 3; ++u)
        if (s.image[u] && s.image[u]->width > 8 && s.image[u]->reserved1 >> 24 == 255 &&
            (s.look->coordinate[u].generator != Generator::Light) &&
            (half_ == Half::None ? s.look->unit[u] < U_FogRamp : !grey(s.image[u]))) return s.image[u]->reserved1;
    return 0;
}

void Painter::mixFog(const Surface& s, const Look& look, u8* v, bool lit) {
    const auto reads = [&](unsigned u) { return look.unit[u] == U_FogRamp || look.unit[u] == kHueUnit; };
    const bool inVertex = look.flags & LookFogInPrimary;
    if (!(s.fogEnd > s.fogStart) || !(inVertex || reads(0) || reads(1) || reads(2))) return;
    float own[3], bright_[3], fog = 0, thing = 0;
    const bool shines = !lit && (light_ || s.pixel.blend == kGlowing || s.pixel.blend == kSparks);
    if (shines) ownColour(look, v, bright_);
    static constexpr float weight[3]{.3f, .5f, .2f};
    const u32 mean = meanOf(s);
    for (unsigned c = 0; c < 3; ++c) {
        const float shade = hd_.shade[c], part = mean ? .8f * kShare[mean >> 8 * c & 255] : .5f;
        own[c] = std::max(part * .5f * (shade + (lit ? kShare[v[P_Konst + c]] * (1 + hd_.gain) : shade)), .03f);
        if (shines) own[c] = bright_[c];
        fog += weight[c] * kShare[v[P_Fog + c]], thing += weight[c] * own[c];
    }
    float bright = fog / thing;
    const float row = fogmix::rowOf(bright);
    fogRow_ = (row + .5f) / fogmix::kRows;
    fogHue_ = 1 + unsigned(row + .5f);
    // Each colour for itself. Where all of a thing's light is gone, the fog has to have its own colour: under the sky the
    // farthest that a thing goes is right. Rooms end before that, and may be a little off there.
    const float far = std::clamp((fogFar_ - s.fogStart) / (s.fogEnd - s.fogStart), 0.f, 1.f) * (hd_.walled ? .9f : 1.f);
    const bool hued = reads(0) ? look.unit[0] == kHueUnit : reads(1) ? look.unit[1] == kHueUnit : look.unit[2] == kHueUnit;
    const bool black = shines && masked(look);
    const bool covers = s.pixel.blend == kCover && far >= .1f;
    float share = 0;
    if (covers) {
        bright = std::clamp(bright, fogmix::kLeast, 4.6f);
        if (hued) bright = fogmix::brightnessOf(float(fogHue_ - 1));
        share = black ? fogmix::glowing(far, bright) : fogmix::whole(far, bright);
        fogStretch_ = fogmix::placeOf(share, bright) / far;
    }
    if (inVertex) {
        fogBend_ = fogmix::bend(std::clamp(bright, .1f, 6.f));
        motion(ownMotion_);
    }
    if (!covers) return;
    for (unsigned c = 0; c < 3; ++c) v[P_Fog + c] = u8(fogmix::colour(kShare[v[P_Fog + c]], black ? 0.f : own[c], far * far, share) * 255 + .5f);
}

// The rows of hand.v.pica for the three units.
void Painter::coordinatesByHand(const Surface& s, const float* step) {
    const Look& look = *s.look;
    float rows[9][4]{};
    unsigned count = 0;
    switches_ = 0;
    for (unsigned u = 0; u < 3; ++u) {
        if (look.unit[u] == U_None) continue;
        const LookCoordinate& c = look.coordinate[u];
        const bool ramp = look.unit[u] == U_FogRamp;
        float(*row)[4] = rows + 3 * u;
        count = 3 * u + 3;
        if (u || ramp) switches_ |= H_More;
        if (ramp) {                  // From the middle of the first texel to the middle of the last one
            row[2][0] = 0.5f / 256, row[2][1] = fogRow_, row[2][2] = 255.f / 256;
            continue;
        }
        const Image* own = s.image[u];
        const Cover* cover = own && own->flags & ImageFrame ? &covers_[own->picture] : nullptr;
        if (c.generator == Generator::Screen && cover && !u) {
            const float halfWidth = window_[2] / 2, halfHeight = window_[3] / 2;
            // The projected base coordinate can reach beyond the last sample of a half-size copy
            // even with zero heat distortion. Keep its centre fixed and pull both edges in one pixel.
            const bool inset = own->picture == u8(Copy::Soft);
            row[0][0] = (inset ? std::max(halfHeight - 1.f, 0.f) : halfHeight) / 256;
            row[0][1] = (inset ? std::max(halfWidth - 1.f, 0.f) : halfWidth) / 512;
            row[0][2] = (float(device::kScreenHeight) - window_[1] - halfHeight) / 256, row[0][3] = 1 - (window_[0] + halfWidth) / 512;
            row[1][0] = -cover->height / 256, row[1][1] = -cover->width / 512;
            row[1][2] = cover->uEnd, row[1][3] = cover->vEnd;
            switches_ |= H_Behind;
            continue;
        }
        if (c.generator != Generator::Texture0 && c.generator != Generator::Texture1) continue;
        const Image& t = imageOf(s, u, false);
        const auto (*m)[4] = s.texture[u] ? s.texture[u]->m : kUnit.m;
        const unsigned n = c.generator == Generator::Texture1;
        const float size[2]{t.flags & ImageWholeS ? 1.f : float(t.width) / float(1u << (t.widthLog2 + t.halved)), t.flags & ImageWholeT ? 1.f : float(t.height) / float(1u << (t.heightLog2 + t.halved))};
        for (unsigned r = 0; r < 2; ++r) {
            // Of a copy of the picture u runs up and v to the left.
            const unsigned from = cover ? 1 - r : r;
            const float by = cover ? (r ? cover->v1 : cover->u1) : size[r];
            row[r][2 * n] = m[from][0] * step[n] * by, row[r][2 * n + 1] = m[from][1] * step[n] * by;
            row[2][r] = (m[from][2] + m[from][3]) * by + (cover ? (r ? cover->v0 : cover->u0) : 0.f);
        }
    }
    if (count) uniforms(R_Texture, count, rows);
}

static constexpr native::PixelState kAsItIs{native::alphaWord(Compare::Always, 0), kBlending, kNoBlend, 0, kWriteColor | kWriteAlpha, 0};

// The HD mode keeps in the picture's alpha how much of the light colour K0 a pixel shows instead of the shadow colour C0,
// times the light's gain: what brighten() adds. An opaque look has no other use for its alpha, so it costs nothing. Where
// a unit and a stage are free, that share is first taken times the sun's image, so a shadow shows C0. False: this look
// does not mix the two, or its alpha is needed.

// The vertex colour's alpha is 1 at all vertices. `solid`: ShapeSolid.
static bool oneAlpha(const Surface& s, bool solid) {
    return !(s.channel[1] & ChannelLit) && (s.channel[1] & ChannelVertexMaterial ? solid : s.colors.material[3] == 255);
}

// Its alpha test lets every pixel through: no image of it has holes, and no other part lies below the limit.
static bool whole(const Surface& s, bool solid) {
    const Look& look = *s.look;
    const u32 test = s.pixel.alphaTest, least = test >> 8 & 255;
    if (!(test & 1) || (test >> 4 & 7) != u32(Compare::GreaterEqual)) return false;
    for (unsigned u = 0; u < 3; ++u)
        if (look.unit[u] < U_FogRamp && (!s.image[u] || s.image[u]->alpha || s.image[u]->flags & ImageFrame)) return false;
    std::uint8_t v[P_Count];
    parametersOf(look, s.colors, v);
    const auto enough = [&](u32 n) { return v[n] >= least; };
    if (look.low[3] == look.high[3] ? !enough(look.low[3]) : !enough(look.high[3]) || !oneAlpha(s, solid)) return false;
    for (unsigned i = 0; i < look.stageCount; ++i) {
        const LookStage& t = look.stage[i];
        const u32 how = t.combiner >> 16 & 15;
        if (how > 1 || t.operand >> 12 & 0xFFF) return false; // Kept, or one times the other
        for (unsigned k = 0; k <= how; ++k) if ((t.source >> (16 + 4 * k) & 15) == 14 && !enough(t.constant[3])) return false;
    }
    return true;
}

// How many colours and alphas a stage takes.
static unsigned taken(u32 how) { return !how ? 1 : how == 4 || how > 7 ? 3 : 2; }
static unsigned coloursOf(const LookStage& t) { return taken(t.combiner & 15); }
static unsigned alphasOf(const LookStage& t) { return taken(t.combiner >> 16 & 15); }

// An alpha of this stage that reads the vertex colour's: the same for all vertices, and the stage's constant is free for it.
static bool constantAlpha(const Surface& s, const LookStage& t, bool solid) {
    if (!oneAlpha(s, solid)) return false;
    for (unsigned k = 0; k < 3; ++k) {
        const u32 operand = t.operand >> 4 * k & 15;
        if ((t.source >> 4 * k & 15) == 14 && (operand == 2 || operand == 3)) return false;
        if ((t.source >> (16 + 4 * k) & 15) == 14 && k < alphasOf(t)) return false;
    }
    return true;
}

// The alpha carries the light beyond the colour to the last pass. This stage leaves it alone, but fog takes its share.
static void handLightOn(Look& look, unsigned i) {
    const bool vertexFog = look.flags & LookFogInPrimary;
    unsigned ramp = vertexFog ? 0 : 16;
    for (unsigned u = 0; u < 3; ++u) if (look.unit[u] == U_FogRamp || look.unit[u] == kHueUnit) ramp = 3 + u;
    LookStage& t = look.stage[i];
    const u32 before = i ? 15 : 0;
    bool fog = false;
    for (unsigned k = 0; k < 3; ++k) fog |= (t.source >> 4 * k & 15) == ramp && (!vertexFog || (t.operand >> 4 * k & 14) == 2);
    t.source = (t.source & 0xFFFF) | (before | (fog ? ramp : before) << 4 | before << 8) << 16;
    t.operand = (t.operand & 0xFFF) | (fog ? 1u << 16 : 0u);
    t.combiner = (t.combiner & 0xFFFF) | (fog ? 1u << 16 : 0u);
    t.scale &= 0xFFFF;
}

// The light of a scene in the Wii U version, as amounts of light:
//     image x painted light x (what the sun does not reach + (K0 - that) x sun)
// What the sun does not reach goes from C0, for what looks down, to the light of the air, for what looks up; `sun` is the
// cosine to it, 0 in its shadows. As colours, nearly the roots of the amounts, that is one colour or another, and the
// vertex program works out both: the first as the colour, and how bright the second is as the alpha. In the sun a scene has
// close to one hue, that of its sunlit ground (P_Dim), so a number is enough; it is off by 1 to 5 of 255 on average.
// In the lava caves of the Wii U the painted colours are numbers: green is the light, red what a place adds that
// glows by itself, at most four times its image as light. hd::hues() gives such a shape a hue without green.
static bool lava(u32 hue) { return hue && !(hue & 0xFF00); }
// The channel that the hue is given beside, and which is how bright it is: green, but in a red cave the red.
static unsigned base(u32 hue) { return !hue || (hue >> 8 & 255) == 128 ? 1 : (hue & 255) == 128 ? 0 : 2; }

// (What the sun does not reach, or the sun by how the surface looks) x the light + the glow. It shows up to twice its
// image: both are halved, and the stage of the image doubles.
bool Painter::lavaLight(Noted& n) const {
    LookStage* const stage = n.look.stage;
    constexpr unsigned more = 4;
    if (n.holes || !n.look.stageCount || n.look.stageCount + more > 6 || n.look.bufferUpdate || (stage[0].combiner & 15) != 1 || (stage[0].scale & 3) > 1) return false;
    std::copy_backward(stage, stage + n.look.stageCount, stage + n.look.stageCount + more);
    n.look.stageCount = u8(n.look.stageCount + more);
    for (unsigned k = 0; k < 12; k += 4)
        if (!(stage[more].source >> k & 15)) stage[more].source |= 15u << k;
    if (half_ != Half::Light) ++stage[more].scale;                                      // Else its blending doubles: kTwice
    // Its alpha is 0: the last pass, which makes the light of the sun brighter, leaves it as it is.
    if (n.sun) {                     // As in roomLight()
        stage[0] = {14u | (3u | 14u << 4) << 16, 0, 9u << 16, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_Cover}};
        stage[1] = {15u | 15u << 4 | 14u << 8 | 14u << 16, 2u << 4, 8, 0, {P_Shade, P_Shade + 1, P_Shade + 2, P_Zero}};
    } else {
        stage[0] = {14u | 14u << 16, 2u << 4, 1, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_Zero}};
        stage[1] = {15u | 14u << 4 | 15u << 16, 0, 2, 0, {P_Shade, P_Shade + 1, P_Shade + 2, P_One}};
    }
    stage[more - 2] = {15u | 15u << 16, 8u << 4, 1, 0, {}};                             // Green
    stage[more - 1] = {14u | 15u << 8 | 15u << 16, 4u << 4, 8, 0, {P_Bright, P_Bright + 1, P_Bright + 2, P_One}}; // Red
    n.at = 1;
    n.room = true;
    for (unsigned i = more; i < n.look.stageCount; ++i) handLightOn(n.look, i);
    return true;
}

bool Painter::roomLight(const Surface& s, Noted& n) const {
    // The room program reuses the light uniforms for painted light.
    // Even an alpha-only lamp needs its own position in both pictures.
    if ((plantPass_ && bare_) || (s.channel[0] | s.channel[1]) & ChannelLit) return false;
    const Look& look = *s.look;
    // Each corner has its own hue: a floor is painted blue, and yellow where the light falls. From blue to yellow it comes
    // from the image of the fog, which has a direction to spare, or from a free unit; how green it is, each shape has one
    // number for (Pose::hues), and without room for one more stage for all of the hue.
    n.lava = painted_ && lava(hue_);
    const auto fits = [&](unsigned more) { // So many stages in front of the look's own
        static constexpr u8 last[]{0, 0x88, 0xCC, 0xEE, 0xFF};
        return look.stageCount + more <= 6 && !(look.bufferUpdate & last[more]);
    };
    if (painted_ && hue_ && !n.lava && base(hue_) == 1 && fits(2)) {
        for (u8 u = 0; u < 3; ++u) if (n.look.unit[u] == U_FogRamp) n.hue = u;
        for (u8 u = 2; u && !n.hue; --u) if (n.look.unit[u] == U_None) n.hue = u;
    }
    for (const auto& c : look.coordinate) if (c.generator == Generator::Light) n.hue = 0;
    if (n.lava) return lavaLight(n);
    // A blue light on a grey room: the ground that it falls on has less red than the shade. That takes a stage of its own, which
    // counts for more than the hue of each corner.
    n.fewer = false;
    if (!n.holes && fits(n.sun ? 3 : 2)) {
        std::uint8_t v[P_Count];
        parametersOf(look, s.colors, v);
        for (unsigned c = 0; c < 3; ++c) n.fewer |= kShare[v[look.high[0] + c]] * (1 + hd_.gain) < hd_.shade[c] - .04f;
        if (n.fewer && !fits(3)) n.hue = 0;
    }
    // The hue in two stages ends at 1 before the light's strength comes in, in three after it.
    const unsigned light = n.hue ? fits(3 + n.fewer) ? 3 : 2 : n.sun ? 2 : 1, more = light + n.fewer;
    LookStage* const stage = n.look.stage;
    if (!fits(more)) return false;
    // Only the first stage shows the colour of the vertices.
    for (unsigned i = 1; i < look.stageCount; ++i)
        for (unsigned k = 0; k < coloursOf(stage[i]); ++k) if (!(stage[i].source >> 4 * k & 15)) return false;
    if (n.holes) {                   // Its alpha has to be one number, because the vertex colour's is needed for the light
        for (unsigned i = 0; i < look.stageCount; ++i)
            for (unsigned k = 0; k < alphasOf(stage[i]); ++k)
                if (!(stage[i].source >> (16 + 4 * k) & 15) && ((stage[i].operand >> (12 + 4 * k) & 15) > 1 || !constantAlpha(s, stage[i], solid_))) return false;
        for (unsigned i = 0; i < look.stageCount; ++i)
            for (unsigned k = 0; k < alphasOf(stage[i]); ++k)
                if (!(stage[i].source >> (16 + 4 * k) & 15)) stage[i].source |= 14u << (16 + 4 * k), stage[i].constant[3] = look.high[3];
    }
    std::copy_backward(stage, stage + look.stageCount, stage + look.stageCount + more);
    n.look.stageCount = u8(look.stageCount + more);
    n.look.bufferUpdate = u8(look.bufferUpdate << more);
    for (unsigned k = 0; k < 12; k += 4)
        if (!(stage[more].source >> k & 15)) stage[more].source |= 15u << k;
    // The alpha is the strength of the light: what the sun's image leaves of it and the light of an overcast sky, up to 1,
    // times how the surface looks. What the sun adds, times that; then the colour of what the sun does not reach, which is
    // there everywhere.
    if (light == 1) stage[0] = {14u | (0u | 14u << 4) << 16, 2u << 4, 8u | 1u << 16, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_One}};
    else {
        stage[0] = n.sun ? LookStage{14u | (3u | 14u << 4) << 16, 0, 9u << 16, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_Cover}} :
                           LookStage{14u, 0, 0, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_One}};
        constexpr LookStage last{15u | 15u << 4 | (15u | 14u << 4) << 16, 2u << 4, 8u | 1u << 16, 0, {P_Zero, P_Zero, P_Zero, P_One}};
        stage[light - 1] = last;
        if (n.hue) {                 // The image has half of the hue
            n.look.unit[n.hue] = kHueUnit;
            stage[0].source |= (3u + n.hue) << 4, stage[0].combiner |= 1;
            if (light == 2) stage[0].scale = 1;
            else {
                stage[1] = {15u | 15u << 4 | 15u << 16, 2u << 4, 1, 1, {}};
                stage[2].source = 15u | (15u | 14u << 4) << 16, stage[2].operand = 0, stage[2].combiner = 2u | 1u << 16;
            }
        }
    }
    // Times (what is left in the full sun + 1 - how much of it there is), which ends at 1.
    if (n.fewer) stage[light] = {14u | 15u << 4 | 15u << 8 | (15u | 14u << 4) << 16, 3u << 4, 9u | 1u << 16, 0, {P_Bright, P_Bright + 1, P_Bright + 2, P_One}};
    n.at = u8(more - 1);
    n.room = true;
    for (unsigned i = more; i < n.look.stageCount && !n.holes; ++i) handLightOn(n.look, i);
    return true;
}

// Leaves, nets and planks need their alpha for the test. Their light gets its gain before the image comes in: the two
// colours are halved, and the stage that multiplies with the image doubles.
bool Painter::lightInside(Noted& n, unsigned at, int first) {
    Look& look = n.look;
    const unsigned times = n.inVertex ? 0 : at + 1;
    if (times >= look.stageCount) return false;
    LookStage& t = look.stage[times];
    const u32 before = times ? 15 : 0, a = t.source & 15, b = t.source >> 4 & 15;
    if ((t.combiner & 15) != 1 || t.operand & 0xFF || (t.scale & 3) > 1 || (a == before) == (b == before)) return false;
    const auto other = [&](u32 source) {     // Does another stage show it?
        for (unsigned i = 0; i < look.stageCount; ++i)
            for (unsigned k = 0; k < coloursOf(look.stage[i]); ++k)
                if (i != (n.inVertex ? times : at) && (look.stage[i].source >> 4 * k & 15) == source) return true;
        return false;
    };
    const auto put = [](u8* to, unsigned from) { for (unsigned c = 0; c < 3; ++c) to[c] = u8(from + c); };
    if (n.inVertex) {
        if (other(0)) return false;
        n.dim = look.low[0];
        put(look.low, P_Dim), put(look.high, P_Bright);
    } else {
        LookStage& mix = look.stage[at];
        for (unsigned k = 0; k < 2; ++k) {
            const u32 source = mix.source >> 4 * k & 15;
            const bool light = (first == 1) == !k;
            if ((source == 0 || source == 13) && other(source)) return false;
            u8* const from = source == 15 ? look.stage[at - 1].constant : source == 14 ? mix.constant : source == 13 ? look.bufferColor : look.low;
            if (!light) n.dim = from[0];
            put(from, light ? P_Bright : P_Dim);
            if (!source) put(look.high, light ? P_Bright : P_Dim);
        }
    }
    ++t.scale;
    return true;
}

// For a look with three images whose alpha changes from vertex to vertex: the vertex colour's constant colour goes to a
// stage of its own, and its red carries the alpha. That leaves the alpha to the fog.
static bool alphaInRed(Look& look) {
    if (look.stageCount > 4 || look.bufferUpdate & 0x88 || !std::equal(look.low, look.low + 3, look.high) || look.unit[2] == U_None) return false;
    LookStage& mix = look.stage[0];
    unsigned uses = 0;
    for (unsigned i = 0; i < look.stageCount; ++i) {
        const LookStage& t = look.stage[i];
        for (unsigned k = 0; k < coloursOf(t); ++k) {
            if (t.source >> 4 * k & 15) continue;
            if (i || t.operand >> 4 * k & 15) return false;
            ++uses;
        }
        for (unsigned k = 0; k < alphasOf(t); ++k)
            if (!(t.source >> (16 + 4 * k) & 15) && (t.operand >> (12 + 4 * k) & 15) > 1) return false;
    }
    if (uses != 1) return false;
    for (unsigned k = 0; k < coloursOf(mix); ++k) if (!(mix.source >> 4 * k & 15)) mix.source |= 15u << 4 * k;
    for (unsigned i = 0; i < look.stageCount; ++i)
        for (unsigned k = 0; k < alphasOf(look.stage[i]); ++k)
            if (!(look.stage[i].source >> (16 + 4 * k) & 15)) look.stage[i].operand += 2u << (12 + 4 * k);
    std::copy_backward(look.stage, look.stage + look.stageCount, look.stage + look.stageCount + 1);
    ++look.stageCount;
    look.bufferUpdate = u8(look.bufferUpdate << 1);
    LookStage& colour = look.stage[0];
    colour = {};
    colour.source = 14 | 14u << 16;
    for (unsigned c = 0; c < 3; ++c) colour.constant[c] = look.low[c];
    colour.constant[3] = P_Zero;
    look.low[0] = look.low[3], look.high[0] = look.high[3], look.select[0] = look.select[3];
    return true;
}

// The sea: its light is not mixed with a shadow colour, the finished water is darker. The fog leaves its unit to the
// sun's map; the corners there are near enough to each other to have it.
bool Painter::waterLight(const Surface& s, Noted& n) {
    n = {};
    n.look = *s.look;
    n.sun = true, n.at = n.mix = 255;
    n.from[0] = 2, n.from[1] = 1, n.from[2] = 0;
    LookStage* const stage = n.look.stage;
    constexpr LookStage darker{3 | 14u << 4 | 15u << 8 | 15u << 16, 0, 9, 0, {P_Shade, P_Shade, P_Shade, P_Zero}}; // (sun + shade) water
    if (n.look.stageCount == 2 && n.look.unit[0] == U_FogRamp && n.look.unit[1] == U_None) { // A room's own sea: its colour and fog
        n.look.unit[2] = n.look.unit[0], n.look.coordinate[2] = n.look.coordinate[0], n.look.unit[0] = U_None;
        for (unsigned shift = 0; shift < 28; shift += shift == 8 ? 8 : 4)
            if ((stage[1].source >> shift & 15) == 3) stage[1].source += 2u << shift;
        stage[2] = stage[1], stage[1] = darker;
        n.look.stageCount = 3;
        return true;
    }
    if (n.look.stageCount != 4 || n.look.unit[2] != U_FogRamp) return false;
    for (unsigned k = 0; k < 12; k += 4)
        if ((stage[3].source >> k & 15) == 5) stage[3].source &= ~(15u << k);
    n.look.flags |= LookFogInPrimary;
    n.look.low[3] = P_Zero, n.look.high[3] = P_One, n.look.select[3] = 3;
    n.look.unit[2] = n.look.unit[0], n.look.coordinate[2] = n.look.coordinate[0], n.look.unit[0] = U_None;
    for (unsigned i = 0; i < 3; ++i)
        for (unsigned shift = 0; shift < 28; shift += shift == 8 ? 8 : 4)
            if ((stage[i].source >> shift & 15) == 3) stage[i].source += 2u << shift;
    stage[4] = stage[3];
    n.look.stageCount = 5;
    stage[3] = darker;
    return true;
}

// The vertex colour is the light itself, from black to white, and no colour of the place changes it.
static bool paintedAlone(const Look& look) {
    for (unsigned c = 0; c < 3; ++c)
        if (look.low[c] != P_Zero || look.high[c] != P_One || look.select[c] != c) return false;
    return true;
}

// Doors and crates without normals show one mix of the place's shadow colour and its light at all corners: a colour that the
// stage takes for its constant. As the vertex colour it is the same number, and says how much of it is light.
static bool mixedOnce(Look& look) {
    if (look.derivedCount < 3 || look.low[0] != P_Zero || look.high[0] != P_Zero || (look.stage[0].combiner & 15) != 1 || look.stage[0].operand & 0xFF) return false;
    LookStage& t = look.stage[0];
    const unsigned at = (t.source & 15) == 14 ? 0 : (t.source >> 4 & 15) == 14 ? 4 : 8;
    if (at == 8 || !(t.source >> (4 - at) & 15)) return false;
    for (unsigned c = 0; c < 3; ++c) {
        if (t.constant[c] < P_Derived || t.constant[c] >= P_Derived + look.derivedCount) return false;
        const native::Derived& d = look.derived[t.constant[c] - P_Derived];
        if (d.a != P_Color + c || d.b != P_Konst + c || d.c != P_Material + c || d.d != P_Zero || d.subtract || d.scale) return false;
    }
    for (unsigned i = 0; i < look.stageCount; ++i)
        for (unsigned k = 0; k < coloursOf(look.stage[i]); ++k) if (!(look.stage[i].source >> 4 * k & 15)) return false;
    t.source &= ~(15u << at);
    for (unsigned c = 0; c < 3; ++c) look.low[c] = u8(P_Color + c), look.high[c] = u8(P_Konst + c), look.select[c] = u8(c);
    return true;
}

// The vertex colour is the share of the place's light: from its shadow colour to its light.
static bool ofThePlace(const Look& look) {
    for (unsigned c = 0; c < 3; ++c)
        if (look.low[c] != P_Color + c || look.high[c] != P_Konst + c || look.select[c] != c) return false;
    return true;
}

// The King of Red Lions has the shadow of his neck as an image that is thrown on his hull, light x image - (light - image
// from above) x how dark. In the HD mode the sun throws it. Without it there is room for the sun's own image.
static bool withoutThrownShadow(Look& look) {
    for (unsigned i = 0; i + 4 < look.stageCount; ++i) {
        LookStage* const t = &look.stage[i];
        const u32 thrown = t[1].source >> 4 & 15, image = t[3].source >> 4 & 15;
        if ((t[0].combiner & 15) != 4 || (t[1].combiner & 15) != 5 || (t[2].combiner & 15) != 1 || (t[3].combiner & 15) != 1 || (t[4].combiner & 15) != 5) continue;
        if ((t[1].source & 15) != 15 || thrown < 3 || thrown > 5 || look.coordinate[thrown - 3].generator != Generator::Position) continue;
        if ((t[2].source & 15) != 15 || (t[3].source & 15) != 13 || image < 3 || image > 5 || (t[4].source & 0xFF) != 0xDF) continue;
        if (look.bufferUpdate != (5u << i)) continue;
        t[1] = t[3];
        t[1].source = (t[1].source & ~15u) | 15u;
        for (unsigned k = i + 2; k + 3 < look.stageCount; ++k) look.stage[k] = look.stage[k + 3];
        look.stageCount -= 3, look.bufferUpdate = 0, look.unit[thrown - 3] = U_None;
        return true;
    }
    return false;
}

// Rock over the lava adds an orange of its own where its alpha is low: two stages before the image and one after it. The
// table has that share in the red, as in all lava caves (pack_hd_tints.py): what is left is the image and the fog.
static bool overLava(Look& look) {
    LookStage* const t = look.stage;
    if (look.stageCount != 5 || look.bufferUpdate != 0x20 || t[0].combiner & 15 || t[1].combiner & 15 || (t[2].combiner & 15) != 1 || (t[3].combiner & 15) != 8) return false;
    t[0] = {(t[2].source & 0xFFF) | 15u << 16, t[2].operand & 0xFFF, 1, t[2].scale & 3, {}};
    t[1] = t[4];
    look.stageCount = 2, look.bufferUpdate = 0;
    return true;
}

bool Painter::noteLight(const Surface& s, Noted& n) const {
    // Not every way through here says all of it. What was left open once drew Link as a wall: the stack's last word.
    n.at = n.dim = n.dark = n.mix = n.hue = 0;
    n.inVertex = n.sun = n.holes = n.share = n.room = n.weaker = n.fewer = false;
    if (s.water) return water_ && waterLight(s, n);
    const bool numbers = painted_ && lava(hue_); // No colours at all: without a sun, too, they must not be seen as they are
    // Sand, paths and the rims of grass lie over the ground as a layer that one can see through. The shadows fall on them, too,
    // and their light gets its gain at once, as that of leaves: the picture's alpha belongs to the ground. An image without
    // colours is often a painted shadow, mist or a beam, and what falls on those is nobody's shadow: such a one has to be
    // lit on the Wii U, as the sand in the Tower of the Gods.
    bool layer = s.pixel.blend == kMixed && stands_ && scene_ && !actor_ && !s.overMask && hd_.reach > 0 && fixed_.sun;
    if (layer) {
        const bool lit = lit_ || (painted_ && !light_ && !unlit_ && !sheet_); // A model without any mark is all lit
        unsigned images = 0;
        for (unsigned u = 0; u < 3; ++u)
            if (s.look->unit[u] < U_FogRamp) ++images, layer &= !grey(s.image[u]) || lit;
        layer &= images > 0;
    }
    if ((hd_.gain <= 0 && hd_.reach <= 0 && !numbers) || cellX_ >= 0 || (s.pixel.blend != kCover && !layer) || !s.look->stageCount) return false;
    Look spare;
    bool red = false;
    if (s.pixel.alphaTest != native::alphaWord(Compare::Always, 0) && s.channel[1] & (ChannelVertexMaterial | ChannelLit) && !oneAlpha(s, solid_) && hd_.reach > 0 && fixed_.sun && !whole(s, solid_)) {
        spare = *s.look;
        red = alphaInRed(spare);
    }
    // Some rooms of the GameCube show their painted light as it is, whatever the colours of the place are: the towers of the
    // Forsaken Fortress, the Master Sword's chamber. Where the Wii U lights them like all others, and there the prison is
    // dark and blue, such a room gets the two colours of the others with its painted light.
    const bool plainRoom = !red && painted_ && s.channel[0] & ChannelVertexMaterial && !(s.channel[0] & ChannelLit) && lit_ && paintedAlone(*s.look);
    if (plainRoom) {
        spare = *s.look;
        for (unsigned c = 0; c < 3; ++c) spare.low[c] = u8(P_Color + c), spare.high[c] = u8(P_Konst + c);
    }
    bool plainThing = false;
    if (!red && !plainRoom && bare_ && !painted_ && s.look->derivedCount > 2 && !(s.channel[0] & (ChannelVertexMaterial | ChannelLit))) spare = *s.look, plainThing = mixedOnce(spare);
    bool freed = false;
    if (!red && !plainRoom && !plainThing && s.look->stageCount > 5 && hd_.reach > 0) {
        spare = *s.look, freed = withoutThrownShadow(spare);
        if (freed && spare.flags & LookFogless && s.fogEnd > s.fogStart) { // There was no room for it, either
            LookStage& fog = spare.stage[spare.stageCount++];
            fog = {14u | 15u << 4 | 0xF0000u, 2u << 8, 4, 0, {P_Fog, P_Fog + 1, P_Fog + 2, P_Zero}};
            spare.flags = u16((spare.flags & ~LookFogless) | LookFogInPrimary);
            spare.low[3] = P_Zero, spare.high[3] = P_One, spare.select[3] = 3;
        }
    }
    bool rock = false;
    if (!red && !plainRoom && !plainThing && !freed && numbers) spare = *s.look, rock = overLava(spare);
    const Look& look = red || plainRoom || plainThing || freed || rock ? spare : *s.look;
    const bool vertexFog = look.flags & LookFogInPrimary;
    n.holes = layer || (s.pixel.alphaTest != native::alphaWord(Compare::Always, 0) && !whole(s, solid_));
    // Which of the two a value is: 1 the light, 2 the shadow, 0 neither.
    const auto kind = [](const std::uint8_t* p) {
        const auto is = [&](unsigned from) { return p[0] == from && p[1] == from + 1 && p[2] == from + 2; };
        return is(P_Konst) ? 1 : is(P_Color) || is(P_Sum) ? 2 : 0;
    };
    // Colours that read an alpha need the one that the look makes. The fog's stays, and so does a stage's constant, but
    // for the one where the light comes in.
    u32 constants = 0;
    for (unsigned i = 0; i < look.stageCount; ++i)
        for (unsigned k = 0; k < 3; ++k) {
            const u32 source = look.stage[i].source >> 4 * k & 15, operand = look.stage[i].operand >> 4 * k & 15;
            if (operand != 2 && operand != 3) continue;
            if (source == 14 && k < coloursOf(look.stage[i])) constants |= 1u << i;
            else if (source == 13 || source >= 14 || (!source && !vertexFog)) return false;
        }
    int at = -1, first = 0;
    n.inVertex = kind(look.low) == 2 && kind(look.high) == 1 && look.select[1] < 4;
    if (n.inVertex) at = 0;
    else for (unsigned i = 0; i < look.stageCount && at < 0; ++i) {
        const LookStage& t = look.stage[i];
        if ((t.combiner & 15) != 4) continue;
        const auto of = [&](unsigned k) {
            const u32 source = t.source >> 4 * k & 15, operand = t.operand >> 4 * k & 15;
            if (operand) return 0;
            if (source == 14) return kind(t.constant);
            if (source == 13) return kind(look.bufferColor);
            if (source == 15 && red && i == 1) return kind(look.stage[0].constant);
            return source == 0 && std::equal(look.low, look.low + 3, look.high) ? kind(look.low) : 0;
        };
        const u32 by = t.source >> 8 & 15;
        first = of(0);
        if (first + of(1) != 3 || by < 3 || by > 5) continue;
        at = int(i);
    }
    if (at < 0 || constants >> at & 1 || (n.holes && constants) || (vertexFog && (n.inVertex || n.holes))) return false;
    n.dark = look.low[0];
    if (!n.inVertex) {
        const LookStage& t = look.stage[at];
        const u32 source = t.source >> (first == 2 ? 0 : 4) & 15;
        n.dark = source == 14 ? t.constant[0] : source == 13 ? look.bufferColor[0] : source == 15 ? look.stage[0].constant[0] : look.low[0];
    }

    n.look = look;
    LookStage* const stage = n.look.stage;
    for (u8 u = 0; u < 3; ++u) n.from[u] = u;
    if (n.holes && !lightInside(n, unsigned(at), first)) return false;
    unsigned free = 0;
    while (free < 3 && look.unit[free] != U_None) ++free;
    // All three have an image: the fog leaves its own to the vertex colour's alpha, if nothing else is there.
    if (free == 3 && hd_.reach > 0 && fixed_.sun && !n.inVertex && look.stageCount < 6) {
        unsigned ramp = 0;
        while (ramp < 3 && look.unit[ramp] != U_FogRamp) ++ramp;
        bool can = ramp < 3;
        const u32 from = 3 + ramp;
        for (unsigned i = 0; i < look.stageCount && can; ++i)
            for (unsigned k = 0; k < 6; ++k) {
                const bool colour = k < 3;
                const u32 source = look.stage[i].source >> (colour ? 4 * k : 4 + 4 * k) & 15, operand = look.stage[i].operand >> 4 * k & 15;
                // As a colour only its alpha is asked for; an alpha that reads the vertex colour's wants a constant.
                if (source == from && colour && operand != 2 && operand != 3) can = false;
                if (!source && colour && (operand == 2 || operand == 3)) can = false;
                if (!source && !colour && n.holes && operand < 2 && k - 3 < alphasOf(look.stage[i])) can &= constantAlpha(s, look.stage[i], solid_);
            }
        if (can) {
            for (unsigned i = 0; i < look.stageCount; ++i)
                for (unsigned k = 0; k < 3; ++k)
                    if ((stage[i].source >> 4 * k & 15) == from) stage[i].source &= ~(15u << 4 * k);
            if (n.holes)
                for (unsigned i = 0; i < look.stageCount; ++i)
                    // Only what the stage takes: a source that it does not use is zero, too, and its constant may be taken.
                    for (unsigned k = 0; k < alphasOf(stage[i]); ++k)
                        if (!(stage[i].source >> (16 + 4 * k) & 15) && (stage[i].operand >> (12 + 4 * k) & 15) < 2) stage[i].source |= 14u << (16 + 4 * k), stage[i].constant[3] = look.high[3];
            n.look.flags |= LookFogInPrimary;
            n.look.low[3] = P_Zero, n.look.high[3] = P_One, n.look.select[3] = 3;
            n.look.unit[ramp] = U_None;
            free = ramp;
        }
    }
    n.sun = hd_.reach > 0 && fixed_.sun && free < 3 && look.stageCount < 6 && !(look.bufferUpdate & 0x88) &&
            !(free && look.coordinate[0].projective);
    if (n.sun && n.inVertex)
        for (unsigned i = 1; i < look.stageCount; ++i)
            for (unsigned k = 0; k < 3; ++k) n.sun &= (look.stage[i].source >> 4 * k & 15) != 0;
    if (!n.sun && hd_.gain <= 0 && !numbers) return false;
    if (n.sun && free) {             // Only unit 0 compares depths
        std::swap(n.look.unit[0], n.look.unit[free]);
        std::swap(n.look.coordinate[0], n.look.coordinate[free]);
        std::swap(n.from[0], n.from[free]);
        for (unsigned i = 0; i < look.stageCount; ++i)
            for (unsigned shift = 0; shift < 28; shift += shift == 8 ? 8 : 4)
                if ((stage[i].source >> shift & 15) == 3) stage[i].source += free << shift;
    }

    // Colour, alpha, red, green, blue of an image: by what name the alpha half finds its values.
    static constexpr u8 name[16]{2, 3, 0, 1, 2, 3, 0, 0, 4, 5, 0, 0, 6, 7, 0, 0};
    // Where the sun does not reach, the light of the air stands for the sun's before it is mixed with the shadow colour:
    // K0 sun + air (1 - sun), two stages.
    bool before_ = n.sun && !n.inVertex && look.stageCount + (red ? 1u : 2u) <= 6 && !(look.bufferUpdate & 0xCC);
    if (before_ && red) {            // The shadow colour lies in a stage of its own: the buffer takes it
        before_ = !(look.bufferUpdate & 15);
        for (unsigned i = 0; i < look.stageCount && before_; ++i)
            for (unsigned k = 0; k < coloursOf(look.stage[i]); ++k) before_ &= (look.stage[i].source >> 4 * k & 15) != 13;
    }
    if (before_) {
        const unsigned mix = unsigned(at) + (red ? 1 : 2);
        if (red) std::copy(stage[0].constant, stage[0].constant + 3, n.look.bufferColor);
        std::copy_backward(stage + at, stage + look.stageCount, stage + look.stageCount + (red ? 1 : 2));
        n.look.stageCount = u8(look.stageCount + (red ? 1 : 2));
        const unsigned from = red ? 0 : unsigned(at);
        const u32 first_ = 0x11u * ((1u << std::min(from, 4u)) - 1);
        n.look.bufferUpdate = u8((look.bufferUpdate & first_) | (look.bufferUpdate & ~first_ & 0x33) << (red ? 1 : 2));
        // The one that is the light: the first of the mix with 1, else the second.
        const unsigned light = first == 1 ? 0 : 4;
        stage[mix].source = (stage[mix].source & ~(15u << light)) | 15u << light;
        if (red) stage[mix].source = (stage[mix].source & ~(15u << (4 - light))) | 13u << (4 - light);
        LookStage &sun = stage[from], &air = stage[from + 1];
        sun = air = {};
        const u32 kept = from ? 15 : 14;
        sun.source = 14 | 3u << 4 | (n.holes ? kept : 14u | 3u << 4) << 16;
        sun.combiner = 1 | (n.holes ? 0u : 1u << 16);
        air.source = 14 | 3u << 4 | 15u << 8 | 15u << 16;
        air.operand = 1u << 4;
        air.combiner = 8;
        for (unsigned c = 0; c < 3; ++c) sun.constant[c] = u8((n.holes ? P_Bright : P_Konst) + c), air.constant[c] = u8(P_Shade + c);
        n.at = u8(from);
        if (n.holes) return true;
    }
    if (n.inVertex && !plainThing && roomLight(s, n)) return true;
    // The vertex colour is the finished mix. Its alpha gets the light's share r, and K0 - air is taken off again:
    // colour - r (1 - sun) (K0 - air), three stages.
    n.share = n.sun && n.inVertex && !n.holes && look.stageCount <= 3 && !look.bufferUpdate;
    if (n.share) {
        std::copy_backward(stage, stage + look.stageCount, stage + look.stageCount + 3);
        n.look.stageCount = u8(look.stageCount + 3);
        stage[0] = {14 | 3u << 4 | (0u | 3u << 4) << 16, 1u << 4, 1 | 1u << 16, 0, {P_Dim, P_Dim + 1, P_Dim + 2, P_Zero}};
        stage[1] = {15 | 0u << 4 | (15u | 14u << 4) << 16, 2u << 4, 1 | 1u << 16, 0, {}};
        stage[2] = {0 | 15u << 4 | 15u << 16, 0, 5, 0, {}};
        for (unsigned k = 0; k < 12; k += 4)
            if (!(stage[3].source >> k & 15)) stage[3].source |= 15u << k;
        n.at = 1;
    }
    const unsigned shaded = n.inVertex ? 0 : unsigned(at) + 1;
    if (n.sun && !before_ && !n.share) {
        std::copy_backward(stage + shaded, stage + look.stageCount, stage + look.stageCount + 1);
        ++n.look.stageCount;
        const u32 first_ = 0x11u * ((1u << std::min(shaded, 4u)) - 1); // Of the stages before it, colours and alphas
        n.look.bufferUpdate = u8((look.bufferUpdate & first_) | (look.bufferUpdate & ~first_ & 0x77) << 1);
        LookStage& shade = stage[shaded];
        const u32 lit = n.inVertex ? 0 : 15;
        shade = {};
        // A painted light stays in the shade, too, where it is only weaker: (sun + shade) light.
        n.weaker = n.inVertex && n.holes && !actor_ && (plantPass_ || painted_);
        shade.source = (n.weaker ? 3u | 14u << 4 | lit << 8 : lit | 14u << 4 | 3u << 8) | (lit | 3u << 4) << 16;
        shade.combiner = (n.weaker ? 9u : 4u) | (n.holes ? 0u : 1u << 16);
        for (unsigned c = 0; c < 3; ++c) shade.constant[c] = u8(P_Shade + c);
        if (n.inVertex)
            for (unsigned k = 0; k < 12; k += 4)
                if (!(stage[1].source >> k & 15)) stage[1].source |= 15u << k;
    }
    const unsigned mixed = before_ ? unsigned(at) + (red ? 1 : 2) : unsigned(at) + (n.sun && n.inVertex ? 1 : 0);
    if (!before_ && !n.share) n.at = u8(mixed);
    n.mix = u8(mixed);
    if (n.holes) return true;
    for (unsigned i = 0; i < n.look.stageCount; ++i) {
        if (n.share && i < 3) continue;
        if (!n.share && (before_ ? i + 2 == mixed || i + 1 == mixed : n.sun && i == shaded)) continue;
        LookStage& t = stage[i];
        if (i == mixed && !n.inVertex) { // The share times the gain, or times what the sun leaves of it
            const u32 by = t.source >> 8 & 15, operand = t.operand >> 8 & 15;
            const u32 value = name[operand] ^ (first == 1 ? 0u : 1u);
            t.source = (t.source & 0xFFFF) | (by | (before_ ? 15u : 14u) << 4 | 14u << 8) << 16;
            t.operand = (t.operand & 0xFFF) | value << 12;
            t.combiner = (t.combiner & 0xFFFF) | 1u << 16;
            t.scale &= 0xFFFF;
        } else handLightOn(n.look, i);
    }
    return true;
}

// Persons and things of the Wii U version have no shadow colour of their own: from the one below to the one above it
// follows the way the surface looks. The vertex colour takes it, where the look has that colour as a constant or at
// every vertex the same, and what the sun does not reach takes it from there, too.
bool Painter::roundLight(Noted& n) const {
    Look& look = n.look;
    if (n.inVertex || n.holes || n.share) return false;
    bool shades = false;
    for (unsigned u = 0; u < 3; ++u) shades |= look.unit[u] != U_None && look.coordinate[u].generator == Generator::Light;
    if (!shades) return false;
    unsigned uses = 0;
    for (unsigned i = 0; i < look.stageCount; ++i)
        for (unsigned k = 0; k < coloursOf(look.stage[i]); ++k) uses += !(look.stage[i].source >> 4 * k & 15) && (look.stage[i].operand >> 4 * k & 15) < 2;
    LookStage& mix = look.stage[n.mix];
    if (uses) {
        bool there = false;
        for (unsigned k = 0; k < 2; ++k) there |= !(mix.source >> 4 * k & 15) && !(mix.operand >> 4 * k & 15);
        if (uses > 1 || !there || look.low[0] != n.dark || !std::equal(look.low, look.low + 3, look.high)) return false;
    } else {
        for (unsigned k = 0; k < 2 && !uses; ++k) {
            const u32 source = mix.source >> 4 * k & 15;
            if (mix.operand >> 4 * k & 15 || !((source == 14 && mix.constant[0] == n.dark) || (source == 13 && look.bufferColor[0] == n.dark))) continue;
            mix.source &= ~(15u << 4 * k);
            ++uses;
        }
        if (!uses) return false;
    }
    for (unsigned i = 0; i < look.stageCount; ++i) {
        LookStage& t = look.stage[i];
        if (t.constant[0] != P_Shade || t.constant[1] != P_Shade + 1) continue;
        for (unsigned k = 0; k < coloursOf(t); ++k) if ((t.source >> 4 * k & 15) == 14) t.source &= ~(15u << 4 * k);
    }
    return true;
}

// The Wii U version adds light to the image of persons and things where they turn away from the eye, before the scene's
// light comes in: light (image + edge). The stage that multiplies the two adds the vertex colour's alpha first. False:
// the look needs that alpha itself, or has no such stage.
bool Painter::edgeLight(Noted& n) const {
    Look& look = n.look;
    if (hd_.edge <= 0 || look.flags & LookFogInPrimary) return false;
    LookStage* times = nullptr;
    for (unsigned i = 0; i < look.stageCount; ++i) {
        LookStage& t = look.stage[i];
        for (unsigned k = 0; k < coloursOf(t); ++k) if (!(t.source >> 4 * k & 15) && (t.operand >> 4 * k & 15) > 1) return false;
        for (unsigned k = 0; k < alphasOf(t); ++k) if (!(t.source >> (16 + 4 * k) & 15)) return false;
        if (times || !i || (t.combiner & 15) != 1 || t.operand & 0xFF) continue;
        const u32 a = t.source & 15, b = t.source >> 4 & 15, image = a == 15 ? b : a;
        if ((a == 15) == (b == 15) || image < 3 || image > 5 || look.unit[image - 3] >= U_FogRamp) continue;
        times = &t;
    }
    if (!times) return false;
    const u32 a = times->source & 15, b = times->source >> 4 & 15;
    times->source = (times->source & ~0xFFFu) | (a == 15 ? b : a) | 15u << 8;
    times->operand = (times->operand & ~0xFFFu) | 2u << 4;
    times->combiner = (times->combiner & ~15u) | 9;     // (A + B) C
    return true;
}

// The same with that light in the image of the ramp from shade to light. Fog and the sun's shadows together leave it no
// other place: nearly everywhere the fog has the alpha. It has the colour of the light that comes to the place without the
// sun, as on the Wii U, and that is the vertex colour (roundLight): over lava an outline is red. A white one was pink there.
// That takes one stage more, in front of all others, and the buffer; the GPU has all six at the same price.
bool Painter::rimLight(Noted& n) const {
    constexpr unsigned kUnit = 2;
    Look& look = n.look;
    if (hd_.rim <= 0 || !fixed_.rim || look.unit[kUnit] >= U_FogRamp || look.coordinate[kUnit].generator != Generator::Light) return false;
    if (look.stageCount >= std::size(look.stage) || look.bufferUpdate) return false;
    Look made = look;
    LookStage* times = nullptr;
    unsigned picture = 0;
    for (unsigned i = 0; i < made.stageCount; ++i) {
        LookStage& t = made.stage[i];
        for (unsigned k = 0; k < 6; ++k) {
            const bool colour = k < 3;
            if (k - (colour ? 0 : 3) < (colour ? coloursOf(t) : alphasOf(t)) && (t.source >> (colour ? 4 * k : 4 + 4 * k) & 15) == 13) return false;
            if (k - (colour ? 0 : 3) >= (colour ? coloursOf(t) : alphasOf(t)) || (t.source >> (colour ? 4 * k : 4 + 4 * k) & 15) != 3 + kUnit) continue;
            const u32 operand = t.operand >> 4 * k & 15; // The colour, alpha or red of a grey image: its red
            if (operand > (colour ? 5u : 3u)) return false; // A lamp's own ramp
            t.operand = (t.operand & ~(15u << 4 * k)) | ((operand & 1) + (colour ? 4 : 2)) << 4 * k;
        }
        if (times || !i || (t.combiner & 15) != 1 || t.operand & 0xFF) continue;
        const u32 a = t.source & 15, b = t.source >> 4 & 15, image = a == 15 ? b : a;
        if ((a == 15) == (b == 15) || image < 3 || image >= 3 + kUnit || made.unit[image - 3] >= U_FogRamp) continue;
        t.source = (t.source & ~0xFFu) | 13u | 15u << 4;
        times = &t, picture = image;
    }
    if (!times) return false;
    std::copy_backward(made.stage, made.stage + made.stageCount, made.stage + made.stageCount + 1);
    ++made.stageCount;
    made.stage[0] = {(3 + kUnit) | picture << 8, 8u, 8, 0, {}}; // Its green x the vertex colour + the image; that one's alpha
    // Where nearly all of that light comes from lava below, the outline has the lava's own red.
    if (hd_.under > 0) made.stage[0].source |= 14u << 4, made.stage[0].constant[0] = P_Bright, made.stage[0].constant[1] = P_Bright + 1, made.stage[0].constant[2] = P_Bright + 2;
    made.bufferUpdate = 1;
    look = made;
    ++n.mix;
    return true;
}

// What stands in the sun's light: how near it is, and for images with holes how much light goes through.
void Painter::caster(const Surface& s, const float* step) {
    using namespace hand;
    static constexpr auto solid = look({{keep(hand::Fixed), keep(hand::Fixed), Nothing}});
    static constexpr auto part = look({{keep(hand::Fixed), keep(hand::Fixed), K1}});
    // Cut where the picture itself is cut. Any higher, and the small images of leaves, whose alpha is a mean, let the sun
    // through in the wide maps: a tree's shadow lost pieces as soon as one took over from a finer one.
    static constexpr auto holes = look({{fourfold(subtract(hand::Fixed, alphaOf(Image0))), keep(hand::Fixed), colorAlpha(K0, Nothing)}});
    static constexpr auto partHoles = look({{fourfold(subtract(hand::Fixed, alphaOf(Image0))), keep(hand::Fixed), colorAlpha(K0, Nothing)},
                                            {add(Before, hand::Fixed), keep(Before), K1}});
    static constexpr native::PixelState nearest{native::alphaWord(Compare::Always, 0), kBlending | 3, kNoBlend, 0, kWriteColor | kWriteAlpha, 0};
    const bool some = s.pixel.alphaTest & 1 && s.pixel.alphaTest != native::alphaWord(Compare::Always, 0);
    unsigned from = 0;               // The unit of the image with the holes
    const auto holed = [&](unsigned u) {
        const Generator g = s.look->coordinate[u].generator;
        return s.look->unit[u] < U_FogRamp && (g == Generator::Texture0 || g == Generator::Texture1) && s.image[u] && s.image[u]->alpha;
    };
    while (some && from < 3 && !holed(from)) ++from;
    const bool tested = some && from < 3;
    Look own = left_ ? tested ? partHoles : part : tested ? holes : solid;
    own.coordinate[0].generator = tested ? s.look->coordinate[from].generator : Generator::Texture0;
    Surface plain_ = hand::surface(own, nearest);
    // A room is seen from its inside: its walls stop the light that comes from behind them, too.
    plain_.pixel.cull = back_ && s.pixel.cull == u32(native::Cull::Back) ? u32(native::Cull::Front) : s.pixel.cull;
    plain_.look = &own;
    if (tested) {
        plain_.image[0] = s.image[from], plain_.texture[0] = s.texture[from];
        const u8 least = u8(std::min<u32>((s.pixel.alphaTest >> 8 & 255) + 32, 255));
        std::fill_n(plain_.colors.konst[0], 4, least);
    }
    std::fill_n(plain_.colors.konst[1], 4, left_);
    casting_ = false;
    last_ = nullptr;
    surface(plain_, step, false);
    casting_ = true;
    last_ = nullptr;
}

// Out of the lamp's reach.
bool Painter::dark(const Matrix& m, const float* center, const float* extent, unsigned eye) const {
    float at[3], away = 0;
    apply(m, center, at);
    for (unsigned i = 0; i < 3; ++i) {
        const float d = std::fabs(at[i] - lampPlace_[eye][i]) - std::fabs(m.m[i][0]) * extent[0] - std::fabs(m.m[i][1]) * extent[1] - std::fabs(m.m[i][2]) * extent[2];
        if (d > 0) away += d * d;
    }
    return away >= lamp_->reach * lamp_->reach;
}

// Grounds of two images and a third that says where each lies leave no unit for the sun's picture: there was neither sun nor
// shadow on them. The images are drawn first, with their fog, and then the light over them, as on a wall without an image.
bool Painter::full(const MeshEntry& e) const {
    const Surface& s = *e.surface;
    const Look& l = *s.look;
    const auto& shape = reinterpret_cast<const Shape*>(reinterpret_cast<const u8*>(e.model) + e.model->shapes)[e.shape];
    if (e.actor || !scene_ || cellX_ >= 0 || marking_ || seen_ < 255 || !e.pose->painted || !(shape.flags & ShapeColor) ||
        shape.flags & (ShapeShines | ShapeUnlit | ShapeSkin) || (hd_.gain <= 0 && !(hd_.reach > 0 && fixed_.sun))) return false;
    if (s.pixel.blend != kCover || s.pixel.alphaTest != native::alphaWord(Compare::Always, 0) || s.marks != Marks::None || s.overMask || s.water || s.sunlit ||
        !(s.channel[0] & ChannelVertexMaterial) || (s.channel[0] | s.channel[1]) & ChannelLit) return false;
    if (l.bufferUpdate || l.low[0] != P_Color || l.high[0] != P_Konst || l.select[1] > 3 || (s.fogEnd > s.fogStart && !(l.flags & LookFogInPrimary))) return false;
    for (const u8 unit : l.unit) if (unit >= U_FogRamp) return false;
    unsigned times = 0;              // One stage shows the vertices' colour, and all that it does is to multiply
    for (unsigned i = 0; i < l.stageCount; ++i) {
        const LookStage& t = l.stage[i];
        bool shows = false;
        for (unsigned k = 0; k < coloursOf(t); ++k) shows |= !(t.source >> 4 * k & 15) && (t.operand >> 4 * k & 15) < 2;
        times += shows ? i && (t.combiner & 15) == 1 && (t.source & 0xFF) == 0xF0 && !(t.operand & 0xFF) && !(t.scale & 3) ? 1 : 8 : 0;
    }
    return times == 1;
}

void Painter::inTwo(const MeshEntry& e) {
    MeshEntry half = e;
    Surface s = *e.surface;
    Look own = *s.look;
    s.look = &own, half.surface = &s;
    for (unsigned i = 0; i < own.stageCount; ++i) {
        LookStage& t = own.stage[i];
        if ((t.combiner & 15) == 1 && (t.source & 0xFF) == 0xF0) t.source |= 15, t.combiner &= ~15u; // What was there before it
    }
    last_ = nullptr, half_ = Half::Images;
    mesh(half);
    for (u8& unit : own.unit) unit = U_None;
    own.flags &= ~LookFogInPrimary;
    own.low[3] = P_Zero, own.high[3] = P_One;
    own.stageCount = 1;
    own.stage[0] = {14u << 4 | 15u << 8 | 14u << 16, 0, 1, 0, {P_One, P_One, P_One, P_One}};
    if (s.fogEnd > s.fogStart) {
        own.unit[1] = U_FogRamp;
        own.coordinate[1] = {Generator::Fog, 0xFF, 0, 0};
        own.stage[own.stageCount++] = {14u | 15u << 4 | 4u << 8 | 15u << 16, 2u << 8, 4, 0, {P_Fog, P_Fog + 1, P_Fog + 2, P_One}};
    }
    last_ = nullptr, half_ = Half::Light;
    if (w_->room(kSurfaceRoom + kGroupRoom)) mesh(half);
    else count_.overflow = true;
    last_ = nullptr, half_ = Half::None;
}

// The light of the lamps near a mesh that was just drawn: its image once more for each, added where it is still seen.
void Painter::lamps(const MeshEntry& e) {
#ifndef WW_PAINTER_OLD
    const Surface& s = *e.surface;
    if (cellX_ >= 0 || e.pose->eye || s.pixel.blend != kCover || !(s.pixel.depth & kWriteDepth) || !(s.pixel.depth & kWriteColor)) return;
    const Look& l = *s.look;
    bool image = false;
    for (unsigned u = 0; u < 3; ++u)
        image |= l.unit[u] < U_FogRamp && (l.coordinate[u].generator == Generator::Texture0 || l.coordinate[u].generator == Generator::Texture1) && s.image[u];
    if (!image) return;
    if (lampStamp_!=stamp_) {        // Each lamp's part of the picture
        lampStamp_=stamp_;
        for (unsigned n=0;n<hd_.lamps;++n) {
            auto& light=lampView_[n];
            light.bounds={};
            for (unsigned k=0;k<moments_;++k) {
                apply(moment_[k].view,hd_.lamp[n].place,light.center[k]);
                light.bounds.include(moment_[k].projection,light.center[k],hd_.lamp[n].reach);
            }
        }
    }
    const ScissorEntry original=scissor_;
    const auto same=[](const ScissorEntry& a,const ScissorEntry& b) {
        return a.x==b.x && a.y==b.y && a.width==b.width && a.height==b.height;
    };
    for (unsigned n = 0; n < hd_.lamps; ++n) {
        lamp_ = &hd_.lamp[n];
        auto area=original;
        const auto& light=lampView_[n];
        if (!light.bounds.intersect(window_,area)) continue;
        if (!same(area,scissor_)) {
            if (!w_->room(32)) { count_.overflow=true; break; }
            clip(area);
        }
        std::memcpy(lampPlace_,light.center,sizeof lampPlace_);
        mesh(e);
    }
    if (!same(original,scissor_)) clip(original);
    lamp_ = nullptr;
    last_ = nullptr;
#else
    (void)e;
#endif
}

constexpr u32 kLampPath = 0x77e59;       // LAMP_PATH of scene_paths.py

void Painter::lampLight(const Surface& s, const float* step) {
    using namespace hand;
    static constexpr auto light = [] {
        Look l = raster(look({{times(Raster, hand::Fixed), times(Image1, Image2), K0},
                              {times(Before, alphaOf(Before)), keep(Before)},
                              {subtract(Before, hand::Fixed), keep(Before), K1},
                              {doubled(times(Before, Image0)), keep(Before)},
                              {times(Before, inverse(alphaOf(Raster))), keep(Before)}}), Nothing, Full);
        l.flags |= LookFogInPrimary;
        return l;
    }();
    static constexpr native::PixelState over{native::alphaWord(Compare::Always, 0), native::kBlending, native::blendWord(Factor::OneMinusDestination, Factor::One), 0,
                                             native::depthWord(Compare::Equal, kWriteColor), 0};
    unsigned from = 0;
    const auto good = [&](unsigned u) {
        const Generator g = s.look->coordinate[u].generator;
        return s.look->unit[u] < U_FogRamp && (g == Generator::Texture0 || g == Generator::Texture1) && s.image[u];
    };
    while (from < 2 && !good(from)) ++from;
    // The first may only be the mask that mixes two others, as on a floor under leaves: then the lower one of the two.
    for (unsigned i = 0, found = 0; i < s.look->stageCount && found < 2; ++i) {
        const LookStage& t = s.look->stage[i];
        for (unsigned k = 0; k < std::min(coloursOf(t), 2u); ++k) {
            const unsigned u = (t.source >> 4 * k & 15) - 3;
            if (u > 2 || (t.operand >> 4 * k & 15) > 1 || !good(u) || (found && !(k && (t.combiner & 15) == 4))) continue;
            from = u, ++found;
        }
    }
    Look own = light;
    own.coordinate[0].generator = s.look->coordinate[from].generator;
    Surface lit = hand::surface(own, over);
    lit.pixel.cull = s.pixel.cull;
    lit.look = &own;
    lit.image[0] = s.image[from], lit.texture[0] = s.texture[from];
    lit.fogStart = s.fogStart, lit.fogEnd = s.fogEnd, lit.fogRound = s.fogRound;
    for (unsigned i = 0; i < 4; ++i) lit.colors.konst[0][i] = lamp_->light[i];
    for (unsigned i = 0; i < 3; ++i) lit.colors.konst[1][i] = u8(.5f * kLampDrowned * hd_.shade[i] * 255 + .5f);
    std::fill_n(lit.colors.material, 4, 255);
    const Hd::Lamp* const lamp = lamp_;
    Light flame{{lamp->place[0], lamp->place[1], lamp->place[2]}, {255, 255, 255, 0}}; // switches() knows how much it is
    lit.channel[0] = lit.channel[1] = 0;
    if (!bare_) lit.channel[0] = ChannelLit | ChannelLight0, lit.light[0] = &flame;
    std::fill_n(lit.colors.ambient, 4, 0);
    lamp_ = nullptr, lampUnits_ = true, last_ = nullptr;
    surface(lit, step, false);
    const float size = 0.5f / lamp->reach;
    float rows[2][6][4]{};
    for (unsigned k = 0; k < moments_; ++k) {
        for (unsigned i = 0; i < 3; ++i) {
            float* const row = rows[k][i < 2 ? i : 3];
            row[i] = size, row[3] = 0.5f - lampPlace_[k][i] * size;
        }
        rows[k][4][3] = 0.5f;
    }
    uniforms(R_Texture + 3, 5, rows[0], moments_ == 2 ? rows[1] : nullptr);
    lamp_ = lamp, lampUnits_ = false, last_ = nullptr, lampFacing_ = 0;
}

// How far beside its surface a place is looked up, along its normal. A soft edge is read from inside: beside a post lies the
// floor behind it.
static float besideOf(const shadow::Map& m) {
    return m.least > 0 ? -.6f * m.pixel() : 0;
}

// How far out of its surface a place is looked up: a step towards the light, which leaves the edge of a shadow where it is.
// Beside the normal it moved it along the ground, by another way wherever the normals change: there Link's shadow and a
// post's did not meet. A pixel of the map is the longer on a surface the less straight the light falls on it (c), and ever
// faster so: the step is `at0` (1 - c / end)^2, and `nearer` less than that where the light falls straight, for the map has a
// distance of its own (Map::aim). It covers all four pixels that are read (shadow::step): with less, walls had stripes and nets.
// The wide map also has to allow for hills that are steep and drawn with few corners, and a face that the light runs along
// needs a long step whatever its normals say: at a c of .08 the map's pixel is 12 pixels deep.
Painter::Step Painter::sunward(const shadow::Map& m) const {
    const bool wide = asUsual(sunSource_) == SunSource::Far && !actor_;
    // Of a boss the map has the far sides (stir()). Its near ones need no distance from themselves, and where two of its
    // parts touch no light comes through any more.
    if (stirs_ && !stands_) return {3 * m.pixel(), 1, std::max(2 * m.pixel(), m.least) - .5f * m.pixel()};
    if (isSlope(sunSource_)) return {(shadow::slopeStep[slopeOf(sunSource_)] - 2) * m.pixel(), 60, 0};
    if (m.least > 0) return {6 * m.pixel(), 1, 1.5f * m.pixel()}; // Soft edges
    return {(wide ? 1.5f : 1) * shadow::flatStep * m.pixel(), 1, (2 - shadow::leastStep) * m.pixel()};
}

const Image& Painter::shadeOf(SunSource source) const {
    const shadow::Map& m = mapOf(source);
    if (!stirs_ || !m.stir) return *m.shade;
    return asUsual(source) == finest() ? *fixed_.sun : *m.stir;
}

void Painter::sunFrom(SunSource source) {
    if (half_ == Half::Images) return;
    if (source == sunSource_ && stirs_ == sunStirs_) return;
    sunSource_ = source, sunStirs_ = stirs_;
    if (source == SunSource::Unlit) image(0, *fixed_.black, 0);
    else { const Image& t = shadeOf(source); image(0, t, &t == fixed_.black ? 0 : 2); }
    if (newImage_) w_->one(reg::UnitConfig, 1u << 16, 4);
    newImage_ = false;
    if (source == SunSource::Unlit) return;
    const shadow::Map& m = mapOf(source);
    if (!sunlit_) {                  // The place of the second light shares its row
        constexpr unsigned index = R_LightPlace1 - R_Projection;
        float first[1][4], second[1][4];
        std::memcpy(first,uniforms_[index],sizeof first);
        const bool two = otherMask_ & (1u << index);
        if (two) std::memcpy(second,otherUniforms_[index],sizeof second);
        first[0][3] = second[0][3] = stirs_ && !stands_ ? 0.f : besideOf(m);
        uniforms(R_LightPlace1, 1, first, two ? second : nullptr);
    }
    sunRows(m);
}
void Painter::sunRows(const shadow::Map& m) {
    if (!sunlit_) {
        // The vertex program makes it s (longest - s c)^2.
        const Step step = sunward(m);
        Matrix from[2]{m.front[0], m.front[1]};
        for (Matrix& f : from) f.m[2][3] += step.nearer / (2 * m.deep);
        uniforms(R_Texture, 3, from[0].m, moments_ == 2 ? from[1].m : nullptr);
        float to[2][1][4]{};
        const float s = std::cbrt(step.at0 / (step.end * step.end));
        for (unsigned v = 0; v < 2 && s > 0; ++v) {
            const float* way = m.front[v].m[2];
            const float length = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
            for (unsigned c = 0; c < 3; ++c) to[v][0][c] = -s * way[c] / length;
            to[v][0][3] = s * step.end;
        }
        return uniforms(R_Texture + 8, 1, to[0], moments_ == 2 ? to[1] : nullptr);
    }
    // The ground that is seen may lie a little lower than the one that is drawn here
    Matrix nearer[2]{m.front[0], m.front[1]};
    for (Matrix& n : nearer) {
        // Behind the soft edges of a walled place the ground asks a little beside itself (besideOf), and so does what lies
        // on it: else the two saw the edge of a shadow in different places, and between them a line was dark twice.
        float along[3];
        for (unsigned r = 0; r < 3; ++r) along[r] = n.m[r][0] * ground_[0] + n.m[r][1] * ground_[1] + n.m[r][2] * ground_[2];
        const float beside = along[2] <= 0 ? besideOf(m) : 0.f;
        for (unsigned r = 0; r < 3; ++r) {
            for (unsigned c = 0; c < 3; ++c) n.m[r][c] *= further_;
            n.m[r][3] += along[r] * beside;
        }
        n.m[2][3] -= 7.2f / m.deep;
    }
    uniforms(R_Texture, 3, nearer[0].m, moments_ == 2 ? nearer[1].m : nullptr);
    static constexpr float still[1][4]{};
    uniforms(R_Texture + 8, 1, still); // No step of its own
}

// The screen's curve is a power of 2.4 of (colour + .055), and only a plain power lets one multiply colours in place of
// light: light x image comes out too bright by .052 (1 - light) (1 - image), 5 of 255 in a dark room, and pale with it. For
// the mean of the image, with the usual painted light, that is taken off the light beforehand.
void Painter::toeOf(const Surface& s) {
    const float kPainted = actor_ ? 1.f : .8f;
    const u32 mean = meanOf(s);
    for (unsigned c = 0; c < 3; ++c) {
        const float image = mean ? std::max(kPainted * kShare[mean >> 8 * c & 255], .1f) : 1.f;
        toe_[c] = plantPass_ ? 0 : .0521f * (1 - image) / image;
    }
}

// What the vertex program needs for roomLight(). `dark`: the colour of an upright surface that the sun does not reach;
// `sun`: K0, without the gain that the last pass gives it. `whole`: a half where the last pass gives none.
// The Wii U adds the sun as light: A + (K - A) x, where x is how straight it falls. Here it is added as a colour: to the root
// of A goes D s(x), which is right for what turns to the sun, and at both ends for all else. It is no longer K's own hue at
// a wall that the sun only grazes, or that has none at all.
Painter::RoomLight Painter::roomColours(const u8* dark, const u8* sun, float gain, float whole) const {
    static constexpr float weight[3]{.3f, .5f, .2f};
    const float height = std::max(hd_.toward[1], 0.f);
    RoomLight l{};
    float upright[3], up[3], added = 1e-4f, half = 0, shaded = 0;
    for (unsigned c = 0; c < 3; ++c) {
        const float k = less(c, kShare[sun[c]] * (1 + gain)) / (1 + gain), hue = hue_ ? float(hue_ >> 8 * c & 255) / 128 : 1.f;
        const float below = less(c, kShare[dark[c]]), above = less(c, hd_.shade[c]);
        upright[c] = below * below, up[c] = above * above - upright[c];
        const float air = std::max(upright[c] + up[c] * height, 0.f), root = std::sqrt(air), full = k * (1 + gain), more = std::max(k - root, 0.f);
        l.sun[c] = std::min(more * hue * whole, 1.f), l.left[c] = 1;
        const float all = full - root;
        added += weight[c] * more, shaded += weight[c] * root;
        half += weight[c] * more * (all > .01f ? (std::sqrt(.5f * (air + full * full)) - root) / all : .5f);
        l.upright[c] = upright[c] * whole * whole, l.up[c] = up[c] * whole * whole;
    }
    // s(x) = x (a - b x): 1 at 1, and right at a half.
    const float bend = std::clamp(4 * half / added - 2, 0.f, 1.f);
    l.upright[3] = 1 + bend, l.up[3] = -bend, l.ground = height;
    // What looks down has as much less than an upright surface as what looks up has more. Under a bright sky nothing would
    // be left of a dark shade: the undersides of leaves, which have a quarter of it, turned black. Rooms have the Wii U's
    // two colours, which end above 0; one least light for all three parts gave a blue shade its missing red.
    float shade = 0, air = 0, lowest = 1;
    for (unsigned c = 0; c < 3; ++c) {
        shade += weight[c] * l.upright[c], air += weight[c] * (l.upright[c] + l.up[c]);
        lowest = std::min({lowest, l.upright[c] + l.up[c], l.upright[c] - l.up[c]});
    }
    l.least = std::max(plantPass_ ? std::max(shade, .45f * air) : lowest, 1e-4f);
    // The last pass makes a (1 + gain a) times the whole of it from the alpha a, the part without the sun too. What a has to
    // be for a light y between 0 and 1, as y (e2 + y (e1 + e0 y)): right at 0, a half and 1.
    const float first = 1 + gain * std::min(shaded / added, 4.f), end = first + gain;
    const float middle = gain > 0 ? (std::sqrt(first * first + 2 * gain * end) - first) / (2 * gain) : .5f;
    l.even[2] = end / first, l.even[1] = 8 * middle - 3 * l.even[2] - 1, l.even[0] = 1 - l.even[2] - l.even[1];
    // The gain makes the light of the air stronger, too, and with it the ground bluer than it is. What the sun adds is
    // therefore what is missing, colour by colour, on level ground, when the sun is low on a slope that it falls on; or on
    // a wall for a shape of walls (floor_), whose shade has another colour: with the ground's, the blue cave of a fairy
    // turned green.
    {
        constexpr float kWall = .65f; // How straight the light falls on walls that it reaches, of the most that it can
        const float level = kShare[floor_], place = level * std::max(height, .5f) + (1 - level) * std::max(kWall * std::sqrt(std::max(1 - height * height, 0.f)), .35f);
        const float y = place * (l.upright[3] + l.up[3] * place), a = std::max(gain > 0 ? y * (l.even[2] + y * (l.even[1] + y * l.even[0])) : y, .1f);
        for (unsigned c = 0; c < 3; ++c) {
            const float k = less(c, kShare[sun[c]] * (1 + gain)), hue = hue_ ? float(hue_ >> 8 * c & 255) / 128 : 1.f;
            const float air = std::max(upright[c] + up[c] * level, 0.f);
            l.sun[c] = std::clamp((std::sqrt(air + std::max(k * k - air, 0.f) * place) / (1 + gain * a) - std::sqrt(air)) / a * hue * whole, 0.f, 1.f);
            if (k * k < air) l.left[c] = std::clamp(std::sqrt(1 + (k * k / air - 1) * place) / (1 + gain * a) - (1 - a), 0.f, 1.f);
        }
    }
    return l;
}

float Painter::towards(const Matrix& view, unsigned c) const {
    return view.m[c][0] * hd_.toward[0] + view.m[c][1] * hd_.toward[1] + view.m[c][2] * hd_.toward[2];
}

// The same look with the fog over it; false: it has it already, or there is no room.
static bool inFog(const Look& look, Look& misty) {
    if (look.flags & LookFogInPrimary || look.stageCount > 5) return false;
    u8 unit = 3;
    for (u8 u = 3; u--;) {
        if (look.unit[u] == U_FogRamp) return false;
        if (look.unit[u] == U_None) unit = u;
    }
    if (unit > 2) {                  // All three have an image: the corners bring it, if nobody asks for their alpha
        for (unsigned i = 0; i < look.stageCount; ++i) {
            const LookStage& t = look.stage[i];
            for (unsigned k = 0; k < 3; ++k) {
                const u32 operand = t.operand >> 4 * k & 15;
                if (k < coloursOf(t) && !(t.source >> 4 * k & 15) && (operand == 2 || operand == 3)) return false;
                if (k < alphasOf(t) && !(t.source >> (16 + 4 * k) & 15) && (t.operand >> (12 + 4 * k) & 15) < 2) return false;
            }
        }
        misty = look, misty.flags = u16((look.flags & ~LookFogless) | LookFogInPrimary);
        misty.low[3] = P_Zero, misty.high[3] = P_One, misty.select[3] = 3;
        misty.stage[misty.stageCount++] = {14u | 15u << 4 | 0xF0000u, 2u << 8, 4, 0, {P_Fog, P_Fog + 1, P_Fog + 2, P_One}};
        return true;
    }
    misty = look, misty.flags = u16(look.flags & ~LookFogless);
    misty.unit[unit] = U_FogRamp;
    misty.coordinate[unit] = {Generator::Fog, 0xFF, 0, 0xFF};
    misty.stage[misty.stageCount++] = {14u | 15u << 4 | (3u + unit) << 8 | 15u << 16, 2u << 8, 4, 0, {P_Fog, P_Fog + 1, P_Fog + 2, P_One}};
    return true;
}

// Pink, like nothing in the game.
static const Surface& loudSurface(u32 cull) {
    static constexpr Look look = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::C0}});
    static Surface pink[3];
    if (!pink[0].look) for (unsigned i = 0; i < 3; ++i) {
        pink[i] = hand::surface(look, hand::pixels(hand::Opaque, hand::DepthWritten, native::Cull(i)));
        pink[i].colors.color[0][0] = pink[i].colors.color[0][2] = pink[i].colors.color[0][3] = 255, pink[i].colors.color[0][1] = 0;
    }
    return pink[cull > 2 ? 0 : cull];
}

// The game lets some colours fall below zero, and what is added to an image then takes light away from it: a bomb flower that
// has withered, Chuchus, the eyes of the giant octopus. The GPU's constants end at zero. Such a look takes the rest off in one
// stage more, with a constant of its own that the material leaves free. False: it adds no such colour, or has no room.
static bool belowZero(const Registers& c) {
    int any = 0;
    for (const auto& color : c.color) any |= color[0] | color[1] | color[2];
    return any < 0;
}
static bool takesAway(const Look& look, const Registers& from, Look& made, Registers& colors) {
    if (!look.stageCount || look.stageCount >= std::size(look.stage)) return false;
    bool taken_[4]{};
    const auto use = [&](unsigned p) { if (p >= P_Konst && p < P_Konst + 16) taken_[(p - P_Konst) / 4] = true; };
    for (unsigned i = 0; i < look.stageCount; ++i) for (const u8 p : look.stage[i].constant) use(p);
    for (unsigned i = 0; i < look.derivedCount; ++i) use(look.derived[i].a), use(look.derived[i].b), use(look.derived[i].c), use(look.derived[i].d);
    for (unsigned c = 0; c < 4; ++c) use(look.low[c]), use(look.high[c]);
    unsigned free = 4;
    while (free && taken_[free - 1]) --free;
    if (free < 2) return false;      // K0 is the light of the place
    --free;
    for (unsigned r = 0; r < 3; ++r) {
        const auto& color = from.color[r];
        if ((color[0] | color[1] | color[2]) >= 0) continue;
        const auto are = [&](const u8* p) { return p[0] == P_Sum + 4 * r && p[1] == p[0] + 1 && p[2] == p[0] + 2; };
        const bool sentOn = are(look.low) && are(look.high);
        for (unsigned i = 0; i < look.stageCount; ++i) {
            const LookStage& t = look.stage[i];
            const unsigned function = t.combiner & 15; // 2 a + b, 8 a b + c, 9 (a + b) c
            if (function != 2 && function != 8 && function != 9) continue;
            for (unsigned k = function == 8 ? 2 : 0; k < (function == 8 ? 3u : 2u); ++k) {
                const u32 source = t.source >> 4 * k & 15;
                if (t.operand >> 4 * k & 15 || !((source == 14 && are(t.constant)) || (!source && sentOn))) continue;
                const unsigned other = 1 - k;
                unsigned at = i;             // The stage whose result is too bright
                if (look.bufferUpdate >> i & 1) { // It waits in the buffer until another stage adds it
                    const auto reads = [&](const LookStage& stage, unsigned from) {
                        for (unsigned n = 0; n < coloursOf(stage); ++n) if ((stage.source >> 4 * n & 15) == from) return true;
                        return false;
                    };
                    if (function == 9 || i + 1 >= look.stageCount || reads(look.stage[i + 1], 15)) return false;
                    unsigned adds = 0;
                    for (unsigned n = i + 2; n < look.stageCount; ++n) { // The next one still reads what was there before
                        if (!reads(look.stage[n], 13)) continue;
                        const LookStage& u = look.stage[n];
                        const unsigned f = u.combiner & 15;
                        if (adds || (f != 8 && f != 2) || (f == 8 && ((u.source & 15) == 13 || (u.source >> 4 & 15) == 13)) || u.operand >> (f == 8 ? 8 : 0) & 15) return false;
                        adds = n;
                    }
                    if (!adds) return false;
                    at = adds;
                } else if (function == 9 && i) return false; // In front of it the stage before would be lost
                const unsigned place = function == 9 ? at : at + 1;
                if (look.bufferUpdate & 0x88 && place < 4) return false;
                made = look;
                std::copy_backward(made.stage + place, made.stage + made.stageCount, made.stage + made.stageCount + 1);
                ++made.stageCount;
                const u32 before = (1u << std::min(place, 4u)) - 1, updates = look.bufferUpdate, colour = updates & 15, alpha = updates >> 4;
                made.bufferUpdate = u8((colour & before) | (colour & ~before) << 1 | ((alpha & before) | (alpha & ~before) << 1) << 4);
                LookStage& less = made.stage[place], &rest = made.stage[function == 9 ? at + 1 : at];
                less = {15u | 14u << 4 | 15u << 16, 0, 5, 0, {}};
                if (function == 9) {
                    less.source = (t.source >> 4 * other & 15) | 14u << 4 | 14u << 16, less.operand = t.operand >> 4 * other & 15;
                    rest.source = (rest.source & ~(15u << 4 * other)) | 15u << 4 * other, rest.operand &= ~(15u << 4 * other);
                } else less.scale = rest.scale & 3, rest.scale &= ~3u;
                for (unsigned c = 0; c < 3; ++c) {
                    less.constant[c] = u8(P_Konst + 4 * free + c);
                    colors.konst[free][c] = clampByte(-color[c]);
                    colors.color[r][c] = std::max<std::int16_t>(color[c], 0);
                }
                less.constant[3] = P_Zero;
                return true;
            }
        }
    }
    return false;
}

void Painter::surface(const Surface& s, const float* step, bool byHand) {
    if (loud_ && s.look != loudSurface(0).look) return surface(loudSurface(s.pixel.cull), step, byHand);
    if (casting_) return caster(s, step);
    if (lamp_) return lampLight(s, step);
    const bool shines = hd_.gain > 0 || hd_.reach > 0;
    const bool sunlit = s.sunlit && hd_.reach > 0 && fixed_.sun && cellX_ < 0;
    sunlit_ = sunlit;
    if (byHand) bare_ = true, painted_ = solid_ = false, hue_ = 0, floor_ = 255;
    const bool short_ = byHand && !(shines && s.pixel.blend == kCover) && !sunlit && plain(s);
    if (last_ == &s && plain_ == short_ && bare_ == lastBare_ && painted_ == lastPainted_ && hue_ == lastHue_ && floor_ == lastFloor_ && solid_ == lastSolid_ && (!kHd || lastStands_ == stands_) && lastStep_[0] == step[0] && lastStep_[1] == step[1]) return;
    if (Look less; belowZero(s.colors)) {
        Surface there = s;
        if (takesAway(*s.look, s.colors, less, there.colors)) {
            there.look = &less;
            last_ = nullptr;
            surface(there, step, byHand);
            last_ = &s;
            return;
        }
    }
    // Nine in ten of the materials that the GameCube's disc leaves out of the fog fade into it on the Wii U: caves, doors, a
    // tavern, the great fairies. Such a look gets a last stage as the converter would have made it.
    if (Look misty; kHd && s.fogEnd > s.fogStart && half_ == Half::None && inFog(*s.look, misty)) {
        Surface there = s;
        there.look = &misty;
        last_ = nullptr;
        surface(there, step, byHand);
        last_ = &s;
        return;
    }
    last_ = &s;
    lastBare_ = bare_, lastPainted_ = painted_, lastHue_ = hue_, lastFloor_ = floor_, lastSolid_ = solid_, lastStands_ = stands_;
    plain_ = short_;
    lastStep_[0] = step[0], lastStep_[1] = step[1];
    Words& w = *w_;
    Noted hd{};
    // No light of the place and no shadow falls on what the Wii U shows as it is painted: caves without a sun, windows.
    const bool sheet = shines && sheet_;
    const bool asPainted = sheet || (unlit_ && !(s.channel[0] & ChannelLit));
    const bool noted = shines && !asPainted && !lampUnits_ && half_ != Half::Images && noteLight(s, hd);
    picked_ = noted && hd.inVertex && !hd.holes;
    // As on the Wii U: the lights shine by themselves, and nothing else but the sky.
    shine_ = Shine::Keep;
    if (marking_) shine_ = strong_ ? Shine::Strong : Shine::Set, shone_ = true;
    else if ((hd_.glow || hd_.corners > 0) && scene_ && cellX_ < 0 && s.marks == Marks::None && (s.pixel.depth & kWriteDepth || s.glows)) { // The crust of lava leaves the depth to the balls in it
        // Things that one can see through have no dark ring around them, either. The arrow of the wind, ghosts and what is
        // frozen are drawn twice, and only the first time, without any colour, do they write their depth.
        const bool thing = actor_ || (!byHand && !stands_);
        if (s.pixel.blend != kCover || !(s.pixel.depth & kWriteColor)) shine_ = thing ? Shine::Person : Shine::Keep;
        else
        shine_ = !(s.glows || (light_ && !byHand)) || s.water || s.sunlit || (!unlit_ && (noted || s.channel[0] & ChannelLit)) ? thing ? Shine::Person : Shine::Clear : strong_ ? Shine::Strong : Shine::Set;
        shone_ |= shine_ == Shine::Set || shine_ == Shine::Strong;
    }
    Look own;
    if (sunlit) {                    // Unit 0 compares depths: its image goes to unit 1. The alpha times the sun's light
        own = *s.look;
        own.unit[1] = own.unit[0], own.coordinate[1] = own.coordinate[0], own.unit[0] = U_None;
        for (unsigned i = 0; i < own.stageCount; ++i)
            for (unsigned shift = 0; shift < 28; shift += shift == 8 ? 8 : 4)
                if ((own.stage[i].source >> shift & 15) == 3) own.stage[i].source += 1u << shift;
        LookStage& sun = own.stage[own.stageCount++];
        sun = {};
        sun.source = 15 | (15u | 3u << 4) << 16;
        sun.combiner = 1u << 16;
    }
    const bool alone = shines && asPainted && painted_ && !sunlit && ofThePlace(*s.look);
    if (alone) {
        own = *s.look;
        for (unsigned c = 0; c < 3; ++c) own.low[c] = P_Zero, own.high[c] = P_One;
    }
    if (sheet) {                     // One colour in place of light and image
        if (!alone) own = *s.look;
        for (unsigned c = 0; c < 3; ++c) own.low[c] = own.high[c] = std::uint8_t(P_Bright + c);
        LookStage& first = own.stage[0];
        first.source &= ~0xFFFu, first.operand &= ~0xFFFu, first.combiner &= ~0xFFFFu;
    }
    const bool rounded = noted && actor_ && cellX_ < 0 && s.channel[0] & ChannelLit && roundLight(hd), rimmed = rounded && rimLight(hd), edged = rounded && !rimmed && edgeLight(hd);
    const Look* made = sunlit || alone || sheet ? &own : noted ? &hd.look : s.look;
    const bool veil = shines && scene_ && cellX_ < 0 && !marking_ && (s.pixel.blend == kMixed || s.pixel.blend == kGlowing) &&
                      !(s.pixel.depth & kWriteDepth && s.pixel.alphaTest & 1) && made->stageCount && made->stageCount <= 4;
    if (veil) {
        if (made != &own) own = *made, made = &own;
        if (!noted && !sunlit) {
            std::uint8_t colours[P_Count];
            parametersOf(own, s.colors, colours);
            rootOfImage(own, s, colours);
        }
        if (s.pixel.blend == kGlowing) addLight(own);
        else inLight(own);
    }
    // What adds its light hides nothing: its alpha says nothing of how bright it is. The halo of a firefly is black around its
    // light, and the whole triangle it is painted on got the mark: dark lines round it on the ground, and light on that.
    if (marking_ && s.pixel.blend != kMixed && made->stageCount && made->stageCount < std::size(own.stage)) {
        if (made != &own) own = *made, made = &own;
        LookStage& bright = own.stage[own.stageCount++]; // (red + green) alpha
        bright = {};
        bright.source = 15 | (15u | 15u << 4 | 15u << 8) << 16, bright.operand = (2u | 4u << 4) << 12, bright.combiner = 9u << 16;
    }
    const Look& look = *made;
    std::uint8_t v[P_Count];
    parametersOf(look, s.colors, v);
    for (unsigned c = 0; c < 3 && sheet; ++c) v[P_Bright + c] = u8(hd_.water[c] * 255);
    if constexpr (kHd) if (rimmed && hd_.under > 0) v[P_Bright] = 255, v[P_Bright + 1] = 64, v[P_Bright + 2] = 26;
    fogRow_ = .5f, fogHue_ = 0, fogStretch_ = 1;
    if (hd_.slowFog && cellX_ < 0) mixFog(s, look, v, noted || half_ == Half::Images);
    // Each half goes over to a fog of its own, whose product is the fog: right where the light is the middle one.
    for (unsigned c = 0; c < 3 && half_ != Half::None; ++c) {
        const float light = std::clamp(.5f * (hd_.shade[c] + kShare[v[P_Konst + c]]), .25f, 1.f);
        v[P_Fog + c] = u8((half_ == Half::Light ? light * (hd.lava ? .5f : 1.f) : std::min(kShare[v[P_Fog + c]] / light, 1.f)) * 255 + .5f);
    }
    constexpr float kWaterShade = .74f; // As the Wii U shows it at noon
    const bool water = noted && s.water;
    if (water) v[P_Shade] = lessShade(u8(kWaterShade * 255), 255);
    v[P_Cover] = u8(hd_.cover * 255 + .5f);
    const bool room = roomy_ = noted && hd.room;
    if (noted && !water && !room) {
        toeOf(s);
        for (unsigned c = 0; c < 3; ++c) {
            v[hd.dark + c] = u8(less(c, kShare[v[hd.dark + c]]) * 255 + .5f);
            v[P_Konst + c] = u8(less(c, kShare[v[P_Konst + c]] * (1 + hd_.gain)) / (1 + hd_.gain) * 255 + .5f);
        }
    }
    // The original mixes C0 and K0 by the painted light. Where that light is the Wii U version's it starts at black.
    // What the sun does not reach still has its shadow colour.
    u8 dark[3]{};
    if (noted) std::copy_n(&v[hd.dark], 3, dark);
    if (painted_ && !room && paintedMix(*s.look)) for (unsigned c = 0; c < 3; ++c) v[s.look->low[c]] = 0;
    RoomLight light;
    if (room) {
        const float whole_ = hd.holes || hd.lava ? .5f : 1.f;
        // Where the image has holes the look's high colour has become P_Bright, which is only made for looks without this
        // light: trees took the colour that the thing before them had left there, and turned green after a green rupee.
        const u32 all = hue_;
        if (hd.lava) hue_ = 0;
        else if (hd.hue) hue_ = (hue_ & 0xFF00) | 0x010001u * u32(std::sqrt(float(hue_ & 255) * float(hue_ >> 16)) + .5f);
        if (hd.lava) toe_[0] = toe_[1] = toe_[2] = 0;
        else toeOf(s);
        light = roomColours(&v[hd.dark], &v[hd.holes ? unsigned(P_Konst) : look.high[0]], hd.holes || hd.lava ? 0 : hd_.gain, whole_);
        hue_ = all;
        for (unsigned c = 0; c < 3 && hd.fewer; ++c) v[P_Bright + c] = u8(light.left[c] * 255 + .5f);
        for (unsigned c = 0; c < 3; ++c) v[P_Dim + c] = u8(light.sun[c] * 255 + .5f);
        for (unsigned c = 0; c < 3 && hd.lava; ++c) {
            constexpr float kGlow = .94f; // Half of the root of four
            v[P_Shade + c] = u8(std::sqrt(std::clamp(light.upright[c] + .3f * light.up[c], 0.f, 1.f)) * 255);
            v[P_Bright + c] = u8(kGlow * hd_.lava[c] * 255);
        }
    }
    if (noted && !water) {
        const float whole_ = hd.holes ? 127.5f : 255.f;
        for (unsigned c = 0; c < 3 && !room; ++c) {
            if (!actor_) {           // The strength of K0 is that of the full sun; this has no normal and is taken for ground
                const float k = kShare[v[P_Konst + c]] * (1 + hd_.gain), height = std::max(hd_.toward[1], 0.f), air = less(c, hd_.shade[c]);
                if (k > 0) v[P_Konst + c] = u8(v[P_Konst + c] * std::sqrt(height + (1 - height) * std::min(air * air / (k * k), 1.f)));
            }
            // What the sun does not reach: a ground has the light of the air there, persons and things their shadow colour.
            // Doors, too, which come with the scenery and have no normals: with the light that a ground has they were teal
            // or brown wherever a room's air is.
            v[P_Shade + c] = actor_ || (bare_ && !stands_ && !plantPass_) ? u8(dark[c] * (whole_ / 255)) : u8(less(c, hd_.shade[c]) * whole_);
            // Without room for the whole sum: what a wall has where half of the light reaches it.
            if (!hd.share && hd.sun && hd.inVertex) v[P_Shade + c] = u8(0.6f * v[P_Shade + c] + 0.4f * v[(hd.holes ? hd.dim : look.low[0]) + c] * (whole_ / 255));
            v[P_Shade + c] = lessShade(v[P_Shade + c], v[P_Konst + c] * (1 + hd_.gain) * (whole_ / 255));
            if (hd.share) v[P_Dim + c] = u8(std::max(int(v[P_Konst + c]) - int(v[P_Shade + c]), 0));
            if (!hd.holes) continue;
            // Cutout vegetation doubles the texture product. In shade,
            // retain a share of diffuse room light, including when C0
            // contains only the dark roots of the painted gradient.
            if (plantPass_ && hd.sun && hd.inVertex)
                v[P_Shade+c]=std::max(v[P_Shade+c],u8(v[P_Konst+c]*.215f));
            v[P_Dim + c] = v[hd.dim + c] / 2;
            v[P_Bright + c] = u8(std::min(255.f, float(v[P_Konst + c]) * (1 + hd_.gain) / 2));
            // A plant's foot is darker in the shade, too, but by less than in the sun: measured in the forest and in old Hyrule.
            if (hd.weaker) v[P_Shade + c] = lessShade(u8(std::min(255.f, hd_.shade[c] * (plantPass_ ? 1.12f : 1.f) * whole_ * 255 / std::max<int>(v[P_Bright + c], 1))), 255);
        }
        Surface bright = s;
        if (!hd.holes) {
            bright.pixel.blend = half_ != Half::Light ? native::kNoBlend : hd.lava ? kTwice : kTimes;
            bright.pixel.alphaTest = native::alphaWord(Compare::Always, 0);
        }
        else if (s.pixel.blend == kMixed) bright.pixel.blend = kOver;
        if (!s.overMask) bright.pixel.depth |= kWriteAlpha;
        pixels(bright);
    } else if (hd_.gain > 0 && cellX_ < 0 && !s.overMask && s.pixel.blend == kCover && s.pixel.depth & kWriteColor) {
        // Opaque without a mix of its own: no light beyond its colour. Leaves and fences need their alpha for the test,
        // so what is left of it takes an even share (the constant of start()).
        Surface plainOne = s;
        const Look& l = look;
        if (s.pixel.alphaTest & 1 && s.pixel.alphaTest != native::alphaWord(Compare::Always, 0) && l.low[1] == P_Color + 1 && l.high[1] == P_Konst + 1)
            plainOne.pixel.blend = 0x00010000u | kConstantAlpha << 24;
        plainOne.pixel.depth |= kWriteAlpha;
        pixels(plainOne);
    } else if (!marking_ && hd_.gain > 0 && cellX_ < 0 && !s.overMask && s.pixel.blend == kMixed && !(s.pixel.depth & kWriteAlpha)) {
        Surface over = s;
        over.pixel.blend = kOver;
        over.pixel.depth |= kWriteAlpha;
        pixels(over);
    } else if (marking_) {
        Surface mark = s;
        mark.pixel.depth &= ~(kWriteColor | kWriteAlpha | kWriteDepth);
        mark.pixel.alphaTest = native::alphaWord(Compare::Greater, 100);
        pixels(mark);
    } else if (veil && s.pixel.blend == kGlowing) {
        Surface added = s;
        added.pixel.blend = kAdded;
        pixels(added);
    } else pixels(s);
    const u8 gain = u8(hd_.gain * 255);

    // ---- Images and coordinates
    u32 bools = 0, units = 0, grey = 0;
    measures_ = false;
    for (unsigned u = 0; u < 3; ++u) {
        measured_[u].rows = 0;
        if (look.unit[u] == U_None) continue;
        if (look.unit[u] == kHueUnit) { // The fog, and across it the hue: rows of a quarter
            image(u, *fixed_.hue[fogHue_], 0);
            units |= 1u << u;
            bools |= 4 * (S_Unit0 << 3 * u);
            static constexpr float rows[2][4]{{255.f / 256, 0, 0, 0.5f / 256}, {0, .25f, 0, 0}};
            uniforms(R_Texture + 3 * u, 2, rows);
            continue;
        }
        if (lampUnits_ && u) {       // From the place in front of the eye
            image(u, *fixed_.lamp, 0);
            units |= 1u << u;
            bools |= 7 * (S_Unit0 << 3 * u);
            continue;
        }
        const LookCoordinate& c = look.coordinate[u];
        const bool ramp = look.unit[u] == U_FogRamp;
        const unsigned from_ = sunlit ? 0 : noted ? hd.from[u] : u;
        const bool rim = rimmed && u == 2;
        const Image& t = rim ? *fixed_.rim : imageOf(s, from_, ramp);
        const bool divided = c.projective && u == 0;
        // Use a finer level for model detail, especially on actors. Keep
        // authored biases, cutout vegetation, projected effects and UI intact.
        const bool modelUV = c.generator == Generator::Texture0 || c.generator == Generator::Texture1;
        const bool detail = !plain_ && !divided && !ramp && modelUV && t.levels > 1 &&
                            !t.levelBias && !(t.flags & (ImageFrame | ImageBlended));
        const int bias = detail ? (actor_ ? 192 : t.alpha ? 0 : 112) : 0;
        image(u, t, divided ? 3 : 0, bias);
        units |= 1u << u;
        if (t.format == PixelFormat::L8 || t.format == PixelFormat::L4) grey |= 1u << u;
        if (plain_) continue;

        const float sx = t.flags & ImageWholeS ? 1.f : float(t.width) / float(1u << (t.widthLog2 + t.halved));
        const float sy = t.flags & ImageWholeT ? 1.f : float(t.height) / float(1u << (t.heightLog2 + t.halved));
        float rows[2][4]{};
        const auto (*m)[4] = s.texture[from_] ? s.texture[from_]->m : kUnit.m;
        u32 from = 0;
        switch (ramp ? Generator::Fog : c.generator) {
        case Generator::Texture0:
        case Generator::Texture1: {
            const unsigned n = c.generator == Generator::Texture1;
            const Image* own = s.image[from_];
            const Cover* cover = own && own->flags & ImageFrame ? &covers_[own->picture] : nullptr;
            for (unsigned r = 0; r < 2; ++r) {
                const unsigned q = cover ? 1 - r : r;
                const float size = cover ? (r ? cover->v1 : cover->u1) : r ? sy : sx;
                rows[r][0] = m[q][0] * step[n] * size, rows[r][1] = m[q][1] * step[n] * size;
                rows[r][3] = (m[q][2] + m[q][3]) * size + (cover ? (r ? cover->v0 : cover->u0) : 0.f);
            }
            from = n ? 3 : 1;
            break;
        }
        case Generator::Position:
        case Generator::Normal: // Its rows depend on the mesh's matrices: measured()
            measured_[u] = {u8(divided ? 3 : 2), c.generator == Generator::Normal, {sx, sy, 1}, u8(from_)};
            measures_ = true;
            continue;
        case Generator::Fog: // From the middle of the first texel to the middle of the last one
            rows[0][0] = 255.f / 256, rows[0][3] = 0.5f / 256, rows[1][3] = fogRow_;
            from = 4;
            break;
        case Generator::Light:
            rows[0][0] = sx;
            if (rim) rows[1][2] = hd_.rim;
            else rows[1][1] = sy;
            break;
        default: break;
        }
        bools |= from * (S_Unit0 << 3 * u);
        uniforms(R_Texture + 3 * u, 2, rows);
    }
    sunny_ = noted && hd.sun;
    if (sunny_ || sunlit) {          // Its coordinates start from the place in front of the eye
        sunSource_ = sunPick_, sunStirs_ = stirs_;
        const Image& shade_ = shadeOf(sunPick_);
        image(0, shade_, &shade_ == fixed_.black ? 0 : 2);
        units |= 1;
        bools |= 7 * S_Unit0;
        sunRows(mapOf(sunPick_));
    }
    // The units go on with what they kept of the image before, now and then: brows turned grey for a picture.
    if (newImage_) w.one(reg::UnitConfig, 1u << 16, 4);
    newImage_ = false;
    set(reg::UnitConfig, units | 1u << 12, units_, 0xB);

    // ---- Stages. Disable a tail once when a shorter material replaces it.
    const unsigned next = std::min<unsigned>(look.stageCount, std::size(stage_));
    const unsigned stages = std::max(activeStages_, next);
    activeStages_ = next;
    for (unsigned i = 0; i < stages; ++i) {
        u32 x[5];
        if (i < look.stageCount) {
            const LookStage& t = look.stage[i];
            x[0] = t.source;
            x[1] = grey ? greyOperand(t.source, t.operand, grey) : t.operand;
            x[2] = t.combiner;
            x[3] = u32(v[t.constant[0]]) | u32(v[t.constant[1]]) << 8 | u32(v[t.constant[2]]) << 16 | u32(v[t.constant[3]]) << 24;
            x[4] = t.scale;
            if (noted && (hd.share || hd.room || !hd.inVertex) && !hd.holes && i == hd.at) x[3] = (x[3] & 0xFFFFFF) | u32(gain) << 24;
        }
        w.changedFive(reg::kStage[i], i < look.stageCount ? x : kIdle, stage_[i]);
    }
    set(reg::CombinerBuffer, u32(look.bufferUpdate & 15) << 8 | u32(look.bufferUpdate >> 4) << 12, buffer_, 7);
    set(reg::CombinerBufferColor, u32(v[look.bufferColor[0]]) | u32(v[look.bufferColor[1]]) << 8 | u32(v[look.bufferColor[2]]) << 16 | u32(v[look.bufferColor[3]]) << 24, bufferColor_);

    // ---- The colour of the vertices
    float rows[R_Pick - R_Fog][4]{};
    const auto row = [&](unsigned r) -> float* { return rows[r - R_Fog]; };
    if (s.fogEnd > s.fogStart) fog(s, row(R_Fog), 0);
    if (look.flags & LookFogInPrimary) bools |= S_FogInAlpha;
    bool raster = false, mixed = false;
    for (unsigned c = 0; c < 4; ++c) {
        const float low = kShare[v[look.low[c]]], high = kShare[v[look.high[c]]];
        const unsigned from = look.select[c];
        if (from == 4) { row(R_Low)[c] = high; continue; }
        row(R_Low)[c] = low;
        row(R_Slope)[c] = high - low;
        if (high != low) raster = true, mixed |= from != c;
    }
    if (room) raster = true;
    else if (picked_) {
        row(R_Low)[3] = 0;
        row(R_Slope)[3] = hd.share ? 1 : hd_.gain;
        raster = mixed = true;
    }
    float around[2][3][4];
    if (rounded) {
        for (unsigned c = 0; c < (edged ? 4u : 3u); ++c) row(R_Low)[c] = 0;
        for (unsigned k = 0; k < moments_; ++k) {
            const auto& view = moment_[k].view.m;
            for (unsigned c = 0; c < 3; ++c) {
                const float share = kShare[v[hd.dark + c]];
                around[k][0][c] = view[c][1];
                around[k][1][c] = share * share;
                around[k][2][c] = share * share * hd_.round[c];
            }
            // By 1 - cos: close to its power of 2.3
            around[k][0][3] = 0;
            around[k][1][3] = edged ? hd_.edge : 0.f;
            around[k][2][3] = edged ? 1.7f * hd_.edge : 0.f;
        }
        raster = mixed = true;
    }
    const bool shades = look.coordinate[0].generator == Generator::Light || look.coordinate[1].generator == Generator::Light || look.coordinate[2].generator == Generator::Light;
    unsigned count = R_MaterialFixed - R_Fog, lights = 0;
    if (raster || shades) {
        for (unsigned c = 0; c < 4; ++c) {
            const u32 channel = s.channel[c == 3];
            if (channel & ChannelVertexMaterial) row(R_MaterialVertex)[c] = 1.f / 255;
            else row(R_MaterialFixed)[c] = kShare[s.colors.material[c]];
        }
        if (room && hd.hue) for (unsigned c = 0; c < 3; ++c) row(R_MaterialFixed)[c] += 1.f / 255; // Black has no hue
        if (room) for (unsigned c = 0; c < 4; ++c) row(R_Low)[c] = 0;
        count = R_Ambient - R_Fog;
        const u32 lit = (s.channel[0] | s.channel[1]) & ChannelLit;
        if (lit) {
            bools |= S_Lit | S_Normals;
            unsigned last = 0;
            for (unsigned c = 0; c < 4; ++c) row(R_Ambient)[c] = s.channel[c == 3] & ChannelLit ? kShare[s.colors.ambient[c]] : 1.f;
            for (unsigned n = 0; n < 2; ++n) {
                float* place = row(R_LightPlace0 + 2 * n);
                float* color = row(R_LightColor0 + 2 * n);
                place[1] = place[3] = 1; // A light that is not there still needs a direction
                const u32 bit = ChannelLit | ChannelLight0 << n;
                const bool rgb = (s.channel[0] & bit) == bit, alpha = (s.channel[1] & bit) == bit;
                const Light* light = s.light[n];
                if (!light || (!rgb && !alpha)) continue;
                last = n;
                apply(moment_[0].view, light->place, place);
                lights |= 1u << n;
                for (unsigned c = 0; c < 3; ++c) color[c] = rgb ? light->color[c] : 0.f;
                color[3] = alpha ? light->color[3] : 0.f;
            }
            if (last) bools |= S_SecondLight;
            count = (last ? R_LightPlace1 + 2 : R_LightPlace0 + 2) - R_Fog;
        }
        if (room) {
            // The painted light of each channel as it is, and green's for the sun.
            float pick[4][4]{};
            for (unsigned c = 0; c < 4; ++c) pick[c][look.select[c == 3 ? base(hue_) : look.select[c] > 3 ? 1 : c] & 3] = 1;
            // Trees have the GameCube's colours, where 0 is the shade and not black. Their alpha is 1 everywhere.
            if (plantPass_ && !painted_ && solid_) {
                constexpr float kFoot = .3f;
                for (auto& p : pick) {
                    for (unsigned c = 0; c < 3; ++c) p[c] *= 1 - kFoot;
                    p[3] = kFoot;
                }
            }
            if (hd.lava) {           // The numbers as they are, and the sun's strength
                std::fill_n(&pick[0][0], 16, 0.f);
                for (unsigned c = 0; c < 4; ++c) pick[c][c] = 1;
            }
            uniforms(R_Pick, 4, pick);
            float around[2][3][4];
            for (unsigned k = 0; k < moments_; ++k) {
                const auto& view = moment_[k].view.m;
                for (unsigned c = 0; c < 3; ++c) around[k][0][c] = bare_ ? 0 : view[c][1];
                around[k][0][3] = light.least; // S_Room
                std::copy_n(light.upright, 4, around[k][1]);
                std::copy_n(light.up, 4, around[k][2]);
                if (hd.lava) for (unsigned c = 0; c < 3; ++c) around[k][1][c] = 1, around[k][2][c] = 0;
            }
            // Without normals it is taken for ground.
            for (unsigned k = 0; k < moments_ && bare_; ++k) {
                for (unsigned c = 0; c < 3 && !hd.lava; ++c) around[k][1][c] += light.up[c], around[k][2][c] = 0;
            }
            uniforms(R_Around, 3, around[0], moments_ == 2 ? around[1] : nullptr);
            bools |= S_Room | S_Picks | S_Normals;
            for (unsigned c = 0; c < 3; ++c) row(R_LightPlace0)[c] = towards(moment_[0].view, c);
            row(R_LightPlace0)[3] = bare_ ? light.ground : 0;
            std::copy_n(light.even, 3, row(R_LightColor0));
            count = R_LightPlace0 + 2 - R_Fog;
        } else if (mixed) {
            bools |= S_Picks;
            // Only mixed channels use the full matrix. Rounded channels
            // stay zero and a picked alpha follows the green selector.
            float pick[4][4]{};
            for (unsigned c = rounded ? (edged ? 4u : 3u) : 0u; c < 4; ++c) {
                const unsigned from = look.select[picked_ && c == 3 ? 1 : c];
                pick[c][from & 3] = row(R_Slope)[c];
            }
            uniforms(R_Pick, 4, pick);
            static constexpr float zero[3][4]{};
            uniforms(R_Around, 3, rounded ? around[0] : zero, rounded && moments_ == 2 ? around[1] : nullptr);
        }
    }
    row(R_LightPlace1)[3] = 0;
    if (rimmed) row(R_LightPlace1)[0] = hd_.under;
    if (noted && hd.sun) {
        bools |= S_Normals;
        row(R_LightPlace1)[3] = stirs_ && !stands_ ? 0.f : besideOf(mapOf(sunPick_));
    }
    const bool round = s.fogEnd > s.fogStart && s.fogRound;
    if (count <= R_LightPlace1 - R_Fog) uniforms(R_LightPlace1, 1, &rows[R_LightPlace1 - R_Fog]);
    if (moments_ == 2 && (lights || round || room)) {
        float others[R_Pick - R_Fog][4];
        std::memcpy(others, rows, count * sizeof rows[0]);
        if (round) fog(s, others[0], 1);
        for (unsigned n = 0; n < 2; ++n)
            if (lights >> n & 1) apply(moment_[1].view, s.light[n]->place, others[R_LightPlace0 + 2 * n - R_Fog]);
        for (unsigned c = 0; c < 3 && room; ++c) others[R_LightPlace0 - R_Fog][c] = towards(moment_[1].view, c);
        uniforms(R_Fog, count, rows, others);
    } else uniforms(R_Fog, count, rows);
    if (plain_) coordinatesByHand(s, step);
    else switches_ = bools;
}

// The matrices of coordinates made from places and normals. As on the disc they start from the vertex as it is in
// the file and follow one joint, the material's. Models the original bent itself (Pose::bent) start from the bent
// vertex, which the vertex program has in front of the eye.
void Painter::measured(const Surface& s, const Pose& pose, unsigned joint, const float* origin) {
    for (unsigned u = 0; u < 3; ++u) {
        const Unit& unit = measured_[u];
        if (!unit.rows) continue;
        const bool world = s.worldTextures >> unit.from & 1;
        const auto& t = s.texture[unit.from] ? s.texture[unit.from]->m : kUnit.m;
        Front spare;
        u8 state = 0;
        const Front* front = pose.bent || (world && !pose.eye) ? nullptr : inFront(pose, joint, spare, state);
        float rows[2][3][4];
        for (unsigned k = 0; k < moments_; ++k) {
            Matrix own;
            const Matrix* from = &kUnit;
            if (pose.bent) from = world ? &moment_[k].back : &kUnit;
            else if (!front) own = inWorld(pose, joint, k), from = &own;
            else if (from = &front->m[k && state & Differs]; world) own = product(moment_[k].back, *from), from = &own;
            const auto& m = from->m;
            for (unsigned r = 0; r < unit.rows; ++r) {
                float* const to = rows[k][r];
                const float x = t[r][0] * unit.size[r], y = t[r][1] * unit.size[r], z = t[r][2] * unit.size[r];
                for (unsigned c = 0; c < 4; ++c) to[c] = x * m[0][c] + y * m[1][c] + z * m[2][c];
                if (unit.normal) to[3] = 0;
                else if (!pose.bent) to[3] += to[0] * origin[0] + to[1] * origin[1] + to[2] * origin[2];
                to[3] += t[r][3] * unit.size[r];
            }
        }
        uniforms(R_Texture + 3 * u, unit.rows, rows[0], moments_ == 2 ? rows[1] : nullptr);
        const u32 bits = pose.bent ? (unit.normal ? 5 : 7) : (unit.normal ? 6 : 2);
        switches_ = (switches_ & ~(7u * (S_Unit0 << 3 * u))) | bits * (S_Unit0 << 3 * u);
        if (pose.bent && unit.normal) switches_ |= S_Normals;
    }
}

void Painter::switches(bool odd) {
    // Stretched normals and the measured coordinates are known only at this point.
    const u32 flags = switches_ | (odd && !plain_ && switches_ & S_Normals ? u32(S_Stretched) : 0u);
    const u32 usual = fixed_.entry[0];
    u32 program = plain_ ? fixed_.entry[1] : hdCode_ == 2 ? sceneEntryLamps(flags, units_, usual)
        : hdCode_ ? sceneEntryHD(flags, units_, usual) : sceneEntry(flags, units_, usual);
    if (kHd && !lamp_ && hdCode_ == 2 && (flags | (units_ & 7u) << 16) == kLampPath) program = usual;
    if (kHd && lamp_ && flags & S_Lit) {
        // The lamps' own path measures how far the lamp is in front of the surface, the others the angle.
        const bool above = program != usual && (flags | (units_ & 7u) << 16) == kLampPath;
        const LampFacing& by = above ? kLampAbove : kLampAngle;
        const float unit = above ? lamp_->reach : 1, facing = by.more / unit;
        if (facing != lampFacing_) {
            float rows[2][2][4];
            for (unsigned k = 0; k < 2; ++k) {
                std::copy_n(lampPlace_[k], 3, rows[k][0]), rows[k][0][3] = 1 + by.least / by.more * unit;
                std::fill_n(rows[k][1], 3, facing), rows[k][1][3] = 0;
            }
            uniforms(R_LightPlace0, 2, rows[0], moments_ == 2 ? rows[1] : nullptr);
            lampFacing_ = facing;
        }
    }
    set(reg::VertexEntry, program, entry_);
    set(reg::Bools, 0x7FFF0000 | (flags & ~u32(S_Room)), bools_);
}

Painter::MeshPlace Painter::placeOf(const Shape& s, const u8* base) {
    return {video_.mesh(base + s.vertices, s.vertexCount * s.stride), video_.mesh(base + s.indices, s.indexCount * 2)};
}

void Painter::vertices(u32 at, u32 flags, unsigned stride, const void* normals) {
    const u32 place = at - kVideoMemory;
    const u32 key = flags | u32(stride) << 16 | (normals ? 1u << 31 : 0);
    if (normals) {
        // A second loader supplies signed 1.14 XYZ and a zero matrix index.
        const u32 extra[3]{device::physical(normals) - kVideoMemory, 1, 8u << 16 | 1u << 28};
        w_->run(reg::VertexBuffer0 + 3, extra, 3);
    } else if (format_ >> 31) {
        static constexpr u32 off[3]{};
        w_->run(reg::VertexBuffer0 + 3, off, 3);
    }
    if (key == format_) {
        w_->one(reg::VertexBuffer0, place);
        return;
    }
    format_ = key;
    // Slots: position, normal with the matrix, two coordinates, colour. A slot the mesh does not have is fixed.
    enum : u32 { Byte = 1, Short = 2, Float = 3 };
    u32 formats = Float | 2 << 2, missing = 0, order = 0, parts = 1;
    const auto slot = [&](unsigned n, bool there, u32 type, unsigned size) {
        if (!there) { missing |= 1u << n; return; }
        formats |= (type | (size - 1) << 2) << 4 * n;
        order |= n << 4 * parts++;
    };
    if (normals) formats |= (Short | 3u << 2) << 4;
    else slot(1, flags & (ShapeNormal | ShapeSkin | ShapeMovement), Short, 4);
    slot(2, flags & ShapeTexture0, flags & ShapeTexture0Float ? Float : Short, 2);
    slot(3, flags & ShapeTexture1, flags & ShapeTexture1Float ? Float : Short, 2);
    slot(4, flags & ShapeColor, Byte, 4);
    const u32 format[2]{formats, missing << 16 | 4u << 28};
    w_->run(reg::VertexFormatLow, format, 2);
    // The GPU keeps these values where it puts those of a vertex: a mesh that has the slot leaves its last one there.
    // Azahar does not do that.
    const u32 buffer[3]{place, order, u32(stride) << 16 | parts << 28};
    w_->run(reg::VertexBuffer0, buffer, 3);
    constants(missing);
}

void Painter::palette(const Front* const* m, unsigned count, bool differs) {
    if (count == 1) {
        // Rigid groups and consecutive HUD quads can reuse slot zero.
        // A Front may live on the stack. Keep only the initialized bytes.
        const auto& f = *m[0];
        const unsigned views = differs ? 2 : 1;
        const auto size = views * sizeof(Matrix);
        if (rigidViews_ == views && bitsOf(f.m[0].m[0][3]) == bitsOf(rigid_.m[0].m[0][3]) &&
            (kHd ? !std::memcmp(f.m, rigid_.m, size) : sameRows(f.m[0].m, rigid_.m[0].m) && (!differs || sameRows(f.m[1].m, rigid_.m[1].m)))) return;
        std::memcpy(rigid_.m, f.m, size);
        rigidViews_ = views;
        if (differs) sync(), other_->rows(R_Palette, 3, f.m[1].m);
        w_->rows(R_Palette, 3, f.m[0].m);
        if (differs) synced();
        return;
    }
    rigidViews_ = 0;
    // Read each matrix directly, without gathering a pointer table for each list.
    if (differs) {
        sync();
        other_->matrices(R_Palette, count, [&](unsigned i) { return m[i]->m[1].m; });
    }
    w_->matrices(R_Palette, count, [&](unsigned i) { return m[i]->m[0].m; });
    if (differs) synced();
}

void Painter::indexed(u32 at, u32 count, bool strip) {
    Words& w = *w_;
    w.one(reg::PrimitiveConfig, strip ? 0x100u : 0x300u, 2);
    w.one(reg::PrimitiveRestart, 1);
    w.one(reg::IndexBuffer, 0x80000000u | (at - kVideoMemory));
    w.one(reg::VertexCount, count);
    w.one(reg::FirstVertex, 0);
    w.one(reg::GeometryConfig, strip ? 0u : 0x100u, 2);
    w.one(reg::GeometryConfig2, strip ? 0u : 0x100u, 2);
    w.one(reg::StartDraw, 0, 1);
    w.one(reg::DrawElements, 1);
    w.one(reg::StartDraw, 1, 1);
    w.one(reg::GeometryConfig, 0, 2);
    w.one(reg::GeometryConfig2, 0, 2);
    w.one(reg::VertexFunction, 1);
    w.one(reg::PrimitiveConfig, 0, 8);
    w.one(reg::PrimitiveConfig, 0, 8);
    if (notes && count_.draws < kNotes) gNoteTriangles[count_.draws] = strip ? count - 2 : count / 3;
    ++count_.draws;
    count_.triangles += strip ? count - 2 : count / 3;
}

void Painter::arrays(unsigned primitive, u32 count) {
    Words& w = *w_;
    w.one(reg::PrimitiveConfig, primitive, 2);
    w.one(reg::PrimitiveRestart, 1);
    w.one(reg::IndexBuffer, 0x80000000u);
    w.one(reg::VertexCount, count);
    w.one(reg::FirstVertex, 0);
    w.one(reg::GeometryConfig2, 1, 1);
    w.one(reg::StartDraw, 0, 1);
    w.one(reg::DrawArrays, 1);
    w.one(reg::StartDraw, 1, 1);
    w.one(reg::GeometryConfig2, 0, 1);
    w.one(reg::VertexFunction, 1);
    if (notes && count_.draws < kNotes) gNoteTriangles[count_.draws] = primitive ? count - 2 : count / 3;
    ++count_.draws;
    count_.triangles += primitive ? count - 2 : count / 3;
}

bool Painter::outside(const float (&planes)[6][4], const float* c, const float* e) const {
    for (const auto& p : planes)
        if (p[0] * c[0] + p[1] * c[1] + p[2] * c[2] + p[3] + std::fabs(p[0]) * e[0] + std::fabs(p[1]) * e[1] + std::fabs(p[2]) * e[2] < 0) return true;
    return false;
}

// The Old 3DS has no second cache: the next joint comes while this one is worked out.
static inline void aheadOf(const Pose& p, unsigned n) {
    const auto two = [](const Matrix& m) { __builtin_prefetch(&m), __builtin_prefetch(m.m[2]); };
    two(p.now[n]);
    if (p.before) two(p.before[n]);
}

bool Painter::behind(const Matrix& now, const Matrix& before, Behind2& b) const {
    if (!veiled_ || casting_ || cellX_ >= 0) return false;
    b.now = product(veils_[0]->view(), now), b.before = product(veils_[1]->view(), before);
    return true;
}
bool Painter::hidden(const Behind2& b, const float* center, const float* extent) const {
    return veils_[0]->hides(b.now, center, extent, 1) && veils_[1]->hides(b.before, center, extent, 1);
}

void Painter::mesh(const MeshEntry& e) {
    const auto* base = reinterpret_cast<const u8*>(e.model);
    const Shape& s = reinterpret_cast<const Shape*>(base + e.model->shapes)[e.shape];
    if (!s.indexCount) return;
    const Surface& look = *e.surface;
    // A zero source alpha preserves the destination. Never skip depth or
    // stencil writers. Case 8614 can still request the unoptimized path.
    if (cellX_ < 0 && look.pixel.blend == kMixed && look.pixel.operation == kBlending &&
        !(look.pixel.depth & (kWriteDepth | kWriteAlpha)) && look.marks == Marks::None) {
        if (emptyAlphaMask(*look.look, look.colors)) return;
    }
    const Pose& pose = *e.pose;
    const auto* group = reinterpret_cast<const Group*>(base + e.model->groups) + s.firstGroup;
    const auto* table = reinterpret_cast<const u16*>(base + e.model->matrixTable);
    stands_ = pose.still;
    if (kHd) stirs_ = stands_ || isBroad(pose);
    motion(false);

    const void* const ownNormals = !casting_ && pose.shadowNormals && !(s.flags & ShapeSkin)
        ? pose.shadowNormals[e.shape] : nullptr;
    bare_ = !(s.flags & ShapeNormal) && !ownNormals;
    if (lamp_ && actor_ && bare_) return; // Nobody knows which side of it faces the flame, and it may be the lantern
    painted_ = pose.painted && s.flags & ShapeColor;
    hue_ = 0, floor_ = 255;
    if (painted_ && pose.hues) floor_ = pose.hues[e.shape][3];
    if (painted_ && pose.hues) hue_ = pose.hues[e.shape][0] | u32(pose.hues[e.shape][1]) << 8 | u32(pose.hues[e.shape][2]) << 16;
    solid_ = s.flags & ShapeSolid;
    light_ = s.flags & ShapeShines, lit_ = s.flags & ShapeLit, unlit_ = s.flags & ShapeUnlit;
    strong_ = light_ && lit_, sheet_ = !light_ && lit_ && unlit_;
    if (strong_ || sheet_) lit_ = false;
    if (loud_ && s.flags & ShapeSkin) return;
    if (s.flags & ShapeSkin) {
        if (lamp_) {                 // Its joints stand for it; none is further from the skin than this
            bool any = false;
            for (unsigned i = 0; i < pose.count && !any; ++i) {
                float at[3], away = 0;
                for (unsigned c = 0; c < 3; ++c) at[c] = pose.now[i].m[c][3] - lamp_->place[c], away += at[c] * at[c];
                any = away < (lamp_->reach + 50) * (lamp_->reach + 50);
            }
            if (!any || !w_->room(kSurfaceRoom)) return;
        }
        if (kHd) {
            const auto& view = moment_[0].view.m[2];
            const auto& joint = pose.now[table[group->firstMatrix]].m;
            fogFar_ = 100 - (view[0] * joint[0][3] + view[1] * joint[1][3] + view[2] * joint[2][3] + view[3]);
        }
        surface(look, s.textureStep, false);
        fogFar_ = 1e9f;
        if (measures_) measured(look, pose, s.joint, s.origin);
        // The skin of a boss reads one map, and only the one that was laid over it holds all of it
        if (sunny_) sunFrom(stirs_ && !stands_ && !isClose_ && level_[1]->known && level_[1]->wide ? SunSource::Middle : sourceOf(pose.now[table[group->firstMatrix]], 150));
        const MeshPlace place = placeOf(s, base);
        vertices(place.vertices, s.flags, s.stride);
        for (unsigned g = 0; g < s.groupCount; ++g) {
            if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
            Front spare[kGroupMatrices];
            const Front* m[kGroupMatrices];
            u8 state = 0;
            for (unsigned k = 0; k < group[g].matrixCount; ++k) {
                if constexpr (!kHd) if (k + 1 < group[g].matrixCount) aheadOf(pose, table[group[g].firstMatrix + k + 1]);
                m[k] = inFront(pose, table[group[g].firstMatrix + k], spare[k], state);
            }
            if (checkJoints_ && group[g].indexCount>=36 &&
                jointBoxes_[0].rejects(*e.model,s,group[g],!pose.bent && !pose.eye,pose.count,moments_,
                    [&](unsigned k)->const auto& { return moment_[k].projection; },
                    [&](unsigned k,unsigned i)->const auto& { return m[i]->m[k].m; })) {
                count_.culled+=group[g].indexCount/3;
                continue;
            }
            switches(state & Odd);
            palette(m, group[g].matrixCount, state & Differs);
            indexed(place.indices + 2 * group[g].firstIndex, group[g].indexCount, false);
        }
        return;
    }
    bool ready = false;
    MeshPlace place{};
    for (unsigned g = 0; g < s.groupCount; ++g) {
        Front f;
        u8 state = 0;
        if (const Front* made = inFront(pose, table[group[g].firstMatrix], f, state); made != &f) {
            f.m[0] = made->m[0];
            if (state & Differs) f.m[1] = made->m[1];
        }
        const unsigned moments = state & Differs ? 2 : 1;
        bool odd = state & Odd;
        if (s.matrixKind) odd = false;
        for (unsigned k = 0; k < moments; ++k) {
            Matrix& m = f.m[k];
            if (s.matrixKind) faceEye(s.matrixKind, m), odd |= uneven(m);
            float origin[3];
            apply(m, s.origin, origin);
            for (unsigned i = 0; i < 3; ++i) m.m[i][3] = origin[i];
        }
        // A picture that shows nothing of it has no planes; `seen` has a bit for each that may.
        Frustum::Planes planes[2];
        const bool boxed = s.groupCount == 1 && (s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0);
        unsigned seen = 0;
        if (boxed) {
            const unsigned tests = moments == 1 && sameProjection_ ? 1 : moments_;
            for (unsigned k = 0; k < tests; ++k)
                if (!moment_[k].frustum.rejects(f.m[k < moments ? k : 0].m, s.extent, planes[k])) seen |= 1u << k;
#ifdef CITROGX_HD_CHECK_PAIRS
            if (check == Check::Everything) seen = 4;
#endif
            if (!seen) {
                count_.culled += s.indexCount / 3;
                return;
            }
        }
        const unsigned own = table[group[g].firstMatrix];
        Behind2 veil;
        const bool veiled = boxed && !pose.eye && !s.matrixKind && behind(pose.now[own], pose.before ? pose.before[own] : pose.now[own], veil);
        const bool gone = veiled && hidden(veil, s.origin, s.extent);
        if (gone) gVeiledTriangles.fetch_add(s.indexCount / 3, std::memory_order_relaxed);
        if (gone && !loud_) {
            count_.culled += s.indexCount / 3;
            return;
        }
        if (loud_ && !gone && (!veiled || !s.clusterCount || (kHd && s.flags >> native::kBeamShift))) return; // A beam is drawn as a whole
        static constexpr float kMiddle[3]{};
        const auto missesLight=[&](const float* center,const float* extent) {
            if (!dark(f.m[0],center,extent)) return false;
            return moments_==1 ||
                   dark(f.m[moments==1 ? 0 : 1],center,extent,1);
        };
        if (lamp_ && (!boxed || missesLight(kMiddle,s.extent))) return;
        if (!w_->room(kGroupRoom + (lamp_ ? kSurfaceRoom : 0))) { count_.overflow = true; return; }
        if (!ready) {
            if (kHd && boxed) {
                fogFar_ = -f.m[0].m[2][3];
                for (unsigned i = 0; i < 3; ++i) fogFar_ += std::fabs(f.m[0].m[2][i]) * s.extent[i];
            }
            surface(look, s.textureStep, false);
            fogFar_ = 1e9f;
            if (measures_) measured(look, pose, s.joint, s.origin);
            place = placeOf(s, base);
            vertices(place.vertices, s.flags, s.stride, sunny_ || roomy_ || lamp_ || pose.vegetation ? ownNormals : nullptr);
            ready = true;
        }
        switches(odd);
        const Front* one = &f;
        palette(&one, 1, moments == 2);
        if (kHd && s.flags >> native::kBeamShift && !sunny_ && beam(s, base, f.m[0])) return;
        // Which of the sun's maps it reads. What stands still is cut where one map ends and the next goes on, so that a
        // place always reads the same one, no matter what it is a part of. What moves reads one map as a whole, without
        // the map that it is drawn into itself.
        const auto& world = pose.now[table[group[g].firstMatrix]];
        const bool follows = half_ == Half::Images && hd_.reach > 0 && fixed_.sun; // Cut like its light, or their depths differ
        const bool mapped = (sunny_ || follows) && boxed && !pose.eye && !isClose_;
        SunWindows maps;
        unsigned cuts = 0;
        SunSource all = sunSource_;
        if (mapped) {
            windowsOf(world, s.origin, maps);
            if (pose.still && !s.matrixKind) {
                unsigned n = 0;
                for (unsigned k = 0; k < maps.count; ++k) {
                    const unsigned c = maps.window[k].covers(kMiddle, s.extent);
                    if (!c && k + 1 < maps.count) continue;
                    if (n != k) maps.window[n] = maps.window[k], maps.source[n] = maps.source[k];
                    ++n;
                    if (c == 2) break;
                }
                maps.count = n, cuts = n - 1;
                all = maps.source[cuts];
            } else all = maps.source[maps.whole(kMiddle, s.extent)];
        } else if (sunny_ && !isClose_ && !pose.eye) all = sourceOf(world, 100);
        // A static opaque material can alternate between lit and unlit
        // thousands of times. Keep all its triangles but draw each source
        // once. Never reorder blended surfaces, marks or animated geometry.
        shadow::ShadowIndices batches;
        const auto depth=look.pixel.depth;
        const auto test=(depth>>4)&7;
        bool groupBySource=mapped && pose.still && !s.matrixKind && !group[g].firstIndex &&
            group[g].indexCount==s.indexCount && look.marks==Marks::None &&
            look.pixel.blend==kCover && (depth&1) && (depth&kWriteDepth) &&
            (test==u32(Compare::Greater) || test==u32(Compare::GreaterEqual)) &&
            batches.prepare(grouped_,s.indexCount);
        const bool filter=mapped && groupBySource && canCullFaces_ &&
            look.pixel.cull==u32(native::Cull::Back) &&
            (!pose.before || !std::memcmp(&world,&pose.before[table[group[g].firstMatrix]],sizeof world));
        const bool divides = cuts && grouped_.begin && grouped_.capacity - grouped_.used > Pieces::kRoom + 4 * s.indexCount;
        if constexpr (kHd) pieces_.clear(s, s.flags & ShapeSkin ? nullptr : pose.shadowNormals ? pose.shadowNormals[e.shape] : nullptr, format_ >> 31);
        // Keep the original path for small materials and tight records.
        u32 from = 0, count = 0;
        const auto send = [&] {
            if (!count) return;
            if (w_->room(kGroupRoom)) indexed(place.indices + 2 * from, count, false);
            else count_.overflow = true;
            count = 0;
        };
        const auto closeBatches = [&] {
            if (!groupBySource) return;
            batches.finish(grouped_,reinterpret_cast<const u16*>(base+s.indices),
                [&](unsigned source, unsigned first, const u16* packed, unsigned amount) {
                    if (!w_->room(kGroupRoom+96)) { count_.overflow=true; return; }
                    sunFrom(SunSource(source));
                    indexed(packed ? device::physical(packed) : place.indices+2*first,amount,false);
                });
            groupBySource=false;
        };
        const auto append = [&](u32 first, u32 size, SunSource source) {
            if (follows) source = sunSource_;
            if (groupBySource) {
                if (batches.append(first,size,unsigned(source))) return;
                closeBatches(); // malformed or unordered range: retain the rest in place
            }
            if (sunny_ && (source != sunSource_ || stirs_ != sunStirs_)) {
                send();
                if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
                sunFrom(source);
            }
            if (count && first != from + count) send(); // A triangle between them was cut
            if (!count) from = first;
            count += size;
        };
        const auto emit = [&](u32 first, u32 size, const float* center, const float* extent) {
            if (!mapped || !pose.still || s.matrixKind || size % 3) return append(first, size, all);
            // The first map that it touches; `parts`: only a part of it lies there
            unsigned near = 0, touch = 0;
            while (near < cuts && !(touch = maps.window[near].covers(center, extent))) ++near;
            const bool parts = near < cuts && touch == 1;
            const auto fallback = maps.source[near];
            const auto* indices = reinterpret_cast<const u16*>(base + s.indices) + first;
            const auto read = [&](u32 i, float (&p)[3]) {
                if (indices[i] >= s.vertexCount) return false;
                std::memcpy(p, base + s.vertices + indices[i]*s.stride, sizeof p);
                return true;
            };
            FaceMask* cache=nullptr;
            if (fixed_.black && !faces_.empty() && size <= 3*native::kClusterTriangles) {
                const u32 key = u32(reinterpret_cast<std::uintptr_t>(indices) >> 1);
                const auto start=key*2654435761u>>22;
                static_assert(kFaceCount==(1u<<10));
                unsigned at=start;
                for (unsigned offset=0;offset<8;++offset) {
                    const auto i=(start+offset)&(kFaceCount-1);
                    if (!faces_[i].indices || faces_[i].indices==indices) { at=i; break; }
                }
                FaceMask& slot=faces_[at];
                const bool other=slot.indices!=indices || slot.size!=size || slot.normals!=ownNormals || std::memcmp(&slot.world,&world,sizeof world);
                // Which faces the sun misses, and which it runs along. That changes slowly with the sun: some in each step.
                const float* const way=level_[0]->way;
                const auto far=[&] { return std::fabs(slot.way[0]-way[0])+std::fabs(slot.way[1]-way[1])+std::fabs(slot.way[2]-way[2]); };
                if (other || (far()>.01f && (faceBudget_>=size || far()>.2f))) {
                    if (!other) faceBudget_-=std::min<unsigned>(faceBudget_,size);
                    if (other) {
                        slot={};
                        slot.size=size;
                        slot.indices=indices;
                        slot.normals=ownNormals;
                        slot.world=world;
                    }
                    std::copy(way,way+3,slot.way);
                    std::fill(std::begin(slot.bits),std::end(slot.bits),0u);
                    for (auto& s : slot.slope) std::fill(std::begin(s),std::end(s),0u);
                    slot.any=false;
                    float plane[2][3];
                    for (unsigned a = 0; a < 2; ++a) for (unsigned c = 0; c < 3; ++c) {
                        const float* const to = level_[0]->look.m[a];
                        plane[a][c] = to[0]*world.m[0][c] + to[1]*world.m[1][c] + to[2]*world.m[2][c];
                    }
                    slot.reach.aim(plane, extent);
                    for (u32 n = 0; n < size/3; ++n) {
                        float p[3][3];
                        const std::int16_t* normal[3];
                        const auto* const from=ownNormals ? static_cast<const u8*>(ownNormals) : s.flags&ShapeNormal ? base+s.vertices+12 : nullptr;
                        for (unsigned i=0;i<3 && from;++i) normal[i]=reinterpret_cast<const std::int16_t*>(from+indices[n*3+i]*(ownNormals ? sizeof(room::Normal) : s.stride));
                        slot.box[n] = {{0, 0}, {255, 255}};
                        if (!read(n*3,p[0]) || !read(n*3+1,p[1]) || !read(n*3+2,p[2])) continue;
                        slot.box[n] = slot.reach.of(p, center);
                        const auto how=shadow::lookup(world, p, way, from ? normal : nullptr);
                        if (how==shadow::Lookup::Usual) continue;
                        const unsigned which = how == shadow::Lookup::None ? 0 : unsigned(how) - unsigned(shadow::Lookup::Slope) + 1;
                        if (!which) slot.bits[n/32] |= 1u << (n%32);
                        for (unsigned b = 0; b < 2; ++b) slot.slope[b][n/32] |= (which >> b & 1) << (n%32);
                        slot.any = true;
                    }
                }
                cache=&slot;
            }
            bool reject=false;
            if (filter && cache) {
                if (!cache->checked || !visibility::close(moment_[0].back,cache->eye)) {
                    std::fill(std::begin(cache->hidden),std::end(cache->hidden),0u);
                    for (unsigned a=0;a<3;++a) cache->eye[a]=moment_[0].back.m[a][3];
                    cache->someHidden=false;
                    for (u32 n=0;n<size/3;++n) {
                        float p[3][3];
                        if (read(n*3,p[0]) && read(n*3+1,p[1]) && read(n*3+2,p[2]) &&
                            visibility::hidden(f.m[0],p)) {
                            cache->hidden[n/32]|=1u<<(n%32);
                            cache->someHidden=true;
                        }
                    }
                    cache->checked=true;
                }
                reject=cache->someHidden && (moments_==1 || visibility::close(moment_[1].back,cache->eye));
            }
            if (!parts && !reject && (!cache || !cache->any)) return append(first,size,fallback);
            u32 start=0;
            auto prev=fallback;
            if (parts) {
                pieces_.cluster(maps.window, near, cuts, center, extent);
                if (cache) pieces_.lines.measure(cache->reach, center, extent);
            }
            const auto leave=[&](u32 n) {
                if (n*3>start) append(first+start,n*3-start,prev);
                start=3*(n+1);
            };
            for (u32 n=0;n<size/3;++n) {
                const auto bit=1u<<(n%32);
                if (reject && cache->hidden[n/32]&bit) {
                    leave(n);
                    ++count_.culled;
                    continue;
                }
                auto source=fallback;
                const unsigned slope = !cache ? 0 : (cache->slope[0][n/32] >> (n%32) & 1) | (cache->slope[1][n/32] >> (n%32) & 1) << 1;
                const auto sloped = [&](SunSource s) { return slope ? onSlope(s, slope - 1) : s; };
                if (cache && cache->bits[n/32]&bit) source=SunSource::Unlit;
                else if (parts) {
                    { // With whole numbers, which settles most of them
                        auto& lines = pieces_.lines;
                        const u16* const t = indices + 3 * n;
                        const auto* const corners = base + s.vertices;
                        unsigned k = cache ? lines.of(cache->box[n]) : shadow::Lines::kUnsure, bits[3];
                        if (k == shadow::Lines::kUnsure) { // Close to a line
                            for (unsigned i = 0; i < 3; ++i) bits[i] = pieces_.bits(corners, s.vertexCount, t[i]);
                            k = lines.of(bits[0] | bits[1] | bits[2], bits[0] & bits[1] & bits[2]);
                        }
                        if (k < shadow::Lines::kAcross) {
                            source = maps.source[k];
                            goto known;
                        }
                        k -= shadow::Lines::kAcross;
                        const unsigned any = bits[0] | bits[1] | bits[2];
                        const unsigned rest = lines.after(k, any, bits[0] & bits[1] & bits[2]), line = lines.only(k, any);
                        const auto own = [&](unsigned m) { return sloped(maps.source[m]); };
                        if (divides && line < shadow::Lines::kMost && rest < shadow::Lines::kAcross &&
                            pieces_.halve(line, bits, own(k), own(rest), corners, t)) {
                            leave(n);
                            continue;
                        }
                    }
                    float p[3][3];
                    if (!read(n*3,p[0]) || !read(n*3+1,p[1]) || !read(n*3+2,p[2])) continue;
                    unsigned k=near, c=0;
                    while (k<cuts && !(c=maps.window[k].covers(p[0],p[1],p[2]))) ++k;
                    if (k<cuts && c==1) {
                        std::array<SunSource,std::extent_v<decltype(maps.source)>> own;
                        std::transform(std::begin(maps.source),std::end(maps.source),own.begin(),sloped);
                        const bool did = divides && splitter_.cut(maps.window,cuts,p,k) &&
                            pieces_.add(splitter_,own.data(),base+s.vertices,indices+3*n);
                        if (did) {
                            leave(n);
                            continue;
                        }
                        while (++k<cuts && maps.window[k].covers(p[0],p[1],p[2])!=2) {}
                    }
                    source=maps.source[k];
                }
            known:
                source = sloped(source);
                if (source==prev) continue;
                if (n*3>start) append(first+start,n*3-start,prev);
                start=n*3;
                prev=source;
            }
            if (start<size) append(first+start,size-start,prev);
        };
        const auto finish = [&] {
            closeBatches();
            send();
            if (kHd && pieces_.count) drawPieces(s);
        };
        if (!s.clusterCount || !boxed) {
            emit(group[g].firstIndex, group[g].indexCount, kMiddle, s.extent);
            finish();
            continue;
        }
        const auto* cluster = reinterpret_cast<const Cluster*>(base + e.model->clusters) + s.firstCluster;
        for (unsigned n = 0; n < s.clusterCount; ++n) {
            const Cluster& c = cluster[n];
            if (!((seen & 4) || (seen & 1 && !outside(planes[0], c.center, c.extent)) || (seen & 2 && !outside(planes[1], c.center, c.extent)))) {
                count_.culled += c.indexCount / 3;
                send();
                continue;
            }
            if (veiled) {
                const float center[3]{s.origin[0] + c.center[0], s.origin[1] + c.center[1], s.origin[2] + c.center[2]};
                const bool away = !gone && hidden(veil, center, c.extent);
                if (away) gVeiledTriangles.fetch_add(c.indexCount / 3, std::memory_order_relaxed);
                if (!gone && away != loud_) { count_.culled += c.indexCount / 3, send(); continue; }
            }
            if (lamp_ && missesLight(c.center,c.extent)) { send(); continue; }
            emit(c.firstIndex, c.indexCount, c.center, c.extent);
        }
        finish();
    }
}

// A body of light in the game's own models, round a firefly and a moblin's lantern: only its inner sides are drawn, wherever
// something lies in front of them, and how far in front does not count. So a firefly at the other end of the wood threw its
// light on the player's cap. Its outer sides go first, without any colour, and mark what lies in front of the whole body.
bool Painter::isBody(const Surface& s) {
    const auto at = Compare(s.pixel.depth >> 4 & 7);
    return s.pixel.depth & 1 && (at == Compare::Less || at == Compare::LessEqual) && !(s.pixel.depth & kWriteDepth) && s.pixel.depth & kWriteColor &&
           s.pixel.cull == u32(native::Cull::Back) && s.marks == Marks::None && (s.pixel.blend >> 20 & 15) == u32(Factor::One);
}
void Painter::body(const MeshEntry& e) {
    MeshEntry side = e;
    Surface s = *e.surface;
    side.surface = &s;
    s.mark = 5;
    s.marks = Marks::Set, s.pixel.cull = u32(native::Cull::Front), s.pixel.depth = native::depthWord(Compare::Less, 0);
    s.pixel.alphaTest = native::alphaWord(Compare::Always, 0);
    last_ = nullptr;
    mesh(side);
    s = *e.surface, s.mark = 5, s.marks = Marks::Outside;
    last_ = nullptr;
    if (w_->room(kSurfaceRoom + kGroupRoom)) mesh(side);
    else count_.overflow = true;
    last_ = nullptr;
}

// Lights shine also where one sees through them: lit windows, and of what has no material sparks and fire, which add their
// light to the picture; smoke, spray and snow do not. They get their mark from the half on that they hide, as the Wii U
// mixes how much things shine by how much they hide.
bool Painter::shinesThrough(const Surface& s) const {
    const u32 from = s.pixel.blend >> 16 & 15, to = s.pixel.blend >> 20 & 15;
    return hd_.glow && scene_ && cellX_ < 0 && s.marks == Marks::None && s.pixel.depth & kWriteColor && !s.overMask && !s.water && !s.sunlit &&
           (light_ || !(s.channel[0] & ChannelLit)) && s.pixel.depth & 1 &&
           (s.pixel.blend == kSparks || (light_ && from == u32(Factor::One) && to == u32(Factor::One)) || (from == u32(Factor::SourceAlpha) && (to == u32(Factor::One) || (light_ && to == u32(Factor::OneMinusSourceAlpha)))));
}

// Light that falls through a hole, the halo of a mirror: a tube with an image on it. As on the Wii U one sees less of it
// towards its outline, where one looks along it. The tube is long and has three rings of corners: along it there are more
// of them the nearer it is, each with the alpha for this step's eye. False: it stays as it is in the file.
bool Painter::beam(const Shape& s, const u8* base, const Matrix& front) {
    constexpr struct { float strength; int power; } kBeam[]{{1, 0}, {.5f, 2}, {.7f, 2}, {1.5f, 2}, {2, 2}, {.8f, 1}, {1.8f, 1}, {1.5f, 0}}; // pack_hd_shines.py
    constexpr unsigned kMost = 128, kEdges = 256, kParts = 6;
    if (!(s.flags & ShapeColor) || s.vertexCount > kMost || s.indexCount > 3 * 128 || !grouped_.begin) return false;
    const auto& how = kBeam[s.flags >> native::kBeamShift];
    const auto* const index = reinterpret_cast<const u16*>(base + s.indices);
    float at[kMost][3], normal[kMost][3]{};
    u8 same[kMost];                  // The first one at this place: where the image ends the tube goes on
    const auto corner = [&](unsigned v) { return base + s.vertices + v * s.stride; };
    float nearest = 1e9f, longest = 0;
    for (unsigned v = 0; v < s.vertexCount; ++v) {
        float p[3];
        std::memcpy(p, corner(v), sizeof p);
        apply(front, p, at[v]);
        for (same[v] = 0; same[v] < v && std::memcmp(corner(same[v]), p, sizeof p);) ++same[v];
        nearest = std::min(nearest, at[v][0] * at[v][0] + at[v][2] * at[v][2]);
    }
    const auto length = [&](unsigned a, unsigned b) {
        const float x = at[a][0] - at[b][0], y = at[a][1] - at[b][1], z = at[a][2] - at[b][2];
        return x * x + y * y + z * z;
    };
    for (unsigned i = 0; i + 3 <= s.indexCount; i += 3) {
        if (std::max({index[i], index[i + 1], index[i + 2]}) >= s.vertexCount) return false;
        const float *a = at[index[i]], *b = at[index[i + 1]], *c = at[index[i + 2]];
        const float u[3]{b[0] - a[0], b[1] - a[1], b[2] - a[2]}, w[3]{c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float n[3]{u[1] * w[2] - u[2] * w[1], u[2] * w[0] - u[0] * w[2], u[0] * w[1] - u[1] * w[0]};
        for (unsigned k = 0; k < 3; ++k)
            for (unsigned r = 0; r < 3; ++r) normal[same[index[i + k]]][r] += n[r];
        longest = std::max(longest, length(index[i], index[i + 1]));
    }
    for (unsigned v = 0; v < s.vertexCount; ++v) {
        float* const n = normal[v];
        const float square = n[0] * n[0] + n[1] * n[1] + n[2] * n[2], scale = square > 1e-12f ? 1 / std::sqrt(square) : 0;
        for (unsigned r = 0; r < 3; ++r) n[r] *= scale;
    }
    const unsigned parts = std::clamp(unsigned(std::sqrt(longest / std::max(nearest, 1.f)) * 3) + 1, 1u, kParts);
    const std::size_t room = (s.vertexCount + (parts - 1) * kEdges) * s.stride + s.indexCount * 2 * (2 * parts - 1) + 64;
    if (room > grouped_.capacity - grouped_.used) return false;

    u8* const own = grouped_.begin + grouped_.used;
    unsigned count = 0;
    const auto put = [&](unsigned a, unsigned b, float t) { // The one at t between two corners
        u8* const to = own + count * s.stride;
        const u8 *const from = corner(a), *const other = corner(b);
        std::memcpy(to, from, s.stride);
        float p[3], q[3], e[3], n[3];
        std::memcpy(p, from, sizeof p), std::memcpy(q, other, sizeof q);
        for (unsigned r = 0; r < 3; ++r) {
            p[r] += (q[r] - p[r]) * t, e[r] = at[a][r] + (at[b][r] - at[a][r]) * t;
            n[r] = normal[same[a]][r] + (normal[same[b]][r] - normal[same[a]][r]) * t;
        }
        std::memcpy(to, p, sizeof p);
        if (t > 0) for (unsigned o = 12; o + 4 < s.stride; o += 2) { // The coordinates, all of them shorts
            std::int16_t x, y;
            std::memcpy(&x, from + o, 2), std::memcpy(&y, other + o, 2);
            x = std::int16_t(float(x) + float(y - x) * t);
            std::memcpy(to + o, &x, 2);
        }
        const float along = n[0] * e[0] + n[1] * e[1] + n[2] * e[2];
        const float square = (n[0] * n[0] + n[1] * n[1] + n[2] * n[2]) * (e[0] * e[0] + e[1] * e[1] + e[2] * e[2]);
        const float seen = square > 1e-12f ? std::min(std::fabs(along) / std::sqrt(square), 1.f) : 1.f;
        const float share = !how.power ? 1.f : how.power == 2 ? seen * std::sqrt(seen) : seen * std::sqrt(std::sqrt(seen)); // 1.5; 1.25 for 1.2
        const float alpha = float(from[s.stride - 1]) + (float(other[s.stride - 1]) - float(from[s.stride - 1])) * t;
        to[s.stride - 1] = u8(std::min(alpha * how.strength * share + .5f, 255.f));
        return u16(count++);
    };
    if (s.flags & (ShapeTexture0Float | ShapeTexture1Float | ShapeNormal | ShapeSkin)) return false;
    for (unsigned v = 0; v < s.vertexCount; ++v) put(v, v, 0);
    struct { u8 a, b; u16 first; } edge[kEdges];
    unsigned edges = 0;
    const auto between = [&](unsigned a, unsigned b) { // The first of the new ones from the lower number to the higher one
        if (a > b) std::swap(a, b);
        for (unsigned i = edges; i--;) if (edge[i].a == a && edge[i].b == b) return edge[i].first;
        edge[edges] = {u8(a), u8(b), u16(count)};
        for (unsigned k = 1; k < parts; ++k) put(a, b, float(k) / float(parts));
        return edge[edges++].first;
    };
    static u16 list[3 * 128 * (2 * kParts - 1)];
    unsigned size = 0;
    for (unsigned i = 0; i < s.indexCount; i += 3) {
        // From the corner that is alone at its ring to the two others
        const float side[3]{length(index[i + 1], index[i + 2]), length(index[i + 2], index[i]), length(index[i], index[i + 1])};
        const unsigned alone = side[0] <= side[1] && side[0] <= side[2] ? 0 : side[1] <= side[2] ? 1 : 2;
        const u16 a = index[i + alone], b = index[i + (alone + 1) % 3], c = index[i + (alone + 2) % 3];
        u16 left = a, right = a;
        if (parts > 1 && edges + 2 > kEdges) return false;
        const u16 toB = parts > 1 ? between(a, b) : 0, toC = parts > 1 ? between(a, c) : 0;
        for (unsigned k = 1; k <= parts; ++k) {
            const auto next = [&](u16 end, u16 first) { return k == parts ? end : u16(first + (a < end ? k - 1 : parts - 1 - k)); };
            const u16 l = next(b, toB), r = next(c, toC);
            list[size++] = left, list[size++] = l, list[size++] = r;
            if (k > 1) list[size++] = left, list[size++] = r, list[size++] = right;
            left = l, right = r;
        }
    }
    grouped_.used += (count * s.stride + 31) & ~std::size_t(31);
    u8* const order = grouped_.begin + grouped_.used;
    std::memcpy(order, list, size * 2);
    grouped_.used += (size * 2 + 31) & ~std::size_t(31);
    vertices(device::physical(own), s.flags, s.stride);
    indexed(device::physical(order), size, false);
    return true;
}

// The parts of the triangles that were cut, for each map.
void Painter::drawPieces(const Shape& s) {
    const auto put = [&](const void* from, std::size_t bytes) -> u8* {
        if (bytes > grouped_.capacity - grouped_.used) return nullptr;
        u8* const to = grouped_.begin + grouped_.used;
        std::memcpy(to, from, bytes);
        grouped_.used += (bytes + 31) & ~std::size_t(31);
        return to;
    };
    const u8* const corners = put(pieces_.vertices.data(), pieces_.count * s.stride);
    const u8* const normals = pieces_.normals ? put(pieces_.normal.data(), pieces_.count * 8) : nullptr;
    if (!corners || (pieces_.normals && !normals)) return;
    vertices(device::physical(corners), s.flags, s.stride, normals);
    for (unsigned source = 0; source < std::size(pieces_.index); ++source) {
        const auto& list = pieces_.index[source];
        if (list.empty()) continue;
        const u8* const at = put(list.data(), list.size() * 2);
        if (!at || !w_->room(kGroupRoom + 96)) { count_.overflow = true; return; }
        sunFrom(SunSource(source));
        indexed(device::physical(at), u32(list.size()), false);
    }
    gHdDynamic[2] += pieces_.count;
}

// One shape for every matrix of the pose: its file holds as many copies as a draw shall take at most.
void Painter::copies(const MeshEntry& e) {
    const auto* base = reinterpret_cast<const u8*>(e.model);
    const Shape& s = *reinterpret_cast<const Shape*>(base + e.model->shapes);
    const Pose& pose = *e.pose;
    const unsigned most = std::min<unsigned>(e.model->drawMatrixCount, kGroupMatrices);
    if (!most) return;
    stands_ = stirs_ = true;
    motion(false);
    bare_ = !(s.flags & ShapeNormal), painted_ = false, hue_ = 0, floor_ = 255;
    solid_ = s.flags & ShapeSolid;
    light_ = lit_ = unlit_ = sheet_ = strong_ = false;
    surface(*e.surface, s.textureStep, false);
    if (measures_) measured(*e.surface, pose, 0, s.origin);
    const MeshPlace place = placeOf(s, base);
    vertices(place.vertices, s.flags, s.stride);
    shadow::RepeatedBox box;
    bool trim=plantPass_ && cellX_<0 && !pose.eye && !s.matrixKind && !lamp_;
#ifdef CITROGX_HD_CHECK_PAIRS
    // The all-draws reference must retain both views' complete batches.
    // The regular pass below still validates the union against each eye.
    if (check==Check::Everything) trim=false;
#endif
    const bool veiled = veiled_ && !casting_ && cellX_ < 0 && !pose.eye;
    const bool bounded=(casting_ || trim || veiled) && box.measure(base+s.vertices,s.vertexCount/most,s.stride); // The first of its equal copies
    // About its root, whichever way it leans
    const float width = std::max(box.extent[0], box.extent[2]), around = 1.1f * std::sqrt(box.extent[0] * box.extent[0] + box.extent[1] * box.extent[1] + box.extent[2] * box.extent[2]) + 0.2f * width;
    // Each plant reads one map as a whole, those of one map together.
    unsigned sources = 1;
    const bool shaded = sunny_ && plantPass_ && !pose.eye && !lamp_;
    if (shaded) {
        sources = 0;
        rowSource_.resize(pose.count);
        for (unsigned i = 0; i < pose.count; ++i) sources |= 1u << (rowSource_[i] = u8(sourceOf(pose.now[i], 60)));
    }
    for (unsigned source = 0; sources >> source; ++source) {
    if (!(sources >> source & 1)) continue;
    if (shaded) sunFrom(SunSource(source));
    for (unsigned done = 0; done < pose.count;) {
        if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
        Front spare[kGroupMatrices];
        const Front* m[kGroupMatrices];
        u8 state = 0;
        unsigned count = 0;
        for (; count < most && done < pose.count; ++done) {
            if (shaded && rowSource_[done] != source) continue;
            if (veiled && bounded) {
                float at[3];
                const auto& m = pose.now[done].m;
                apply(pose.now[done], box.center, at);
                float size = 0;      // Each may be drawn larger than its model: the light around a flame
                for (unsigned c = 0; c < 3; ++c) size = std::max(size, m[0][c] * m[0][c] + m[1][c] * m[1][c] + m[2][c] * m[2][c]);
                const float reach = around * std::sqrt(size) + 5;
                if ((veils_[0]->hides(at, reach, 1) && veils_[1]->hides(at, reach, 1)) != loud_) continue;
            }
            m[count] = inFront(pose, done, spare[count], state);
            if (trim && bounded) {
                // Shadow submission above is independent of camera culling.
                // Keep a complete copy whenever either interpolated view
                // can see any part of its transformed bounding box.
                const auto visible=[&](unsigned k) {
                    const auto& tr=m[count]->m[k && (state&Differs) ? 1 : 0];
                    Matrix at=tr;
                    float center[3];
                    apply(tr,box.center,center);
                    for (unsigned i=0;i<3;++i) at.m[i][3]=center[i];
                    Frustum::Planes planes;
                    return !moment_[k].frustum.rejects(at.m,box.extent,planes);
                };
                if (!visible(0) && (moments_==1 || !visible(1))) continue;
            }
            // Hundreds of blades: only those throw a shadow whose shadow can be seen from near.
            // A moving blade can cross the edge of the close shadow map between
            // pictures. Both lists use this batch, so keep it for either one.
            if (casting_) {
                const auto inside = [&](const Matrix& matrix) {
                    return !bounded || shadow::overlaps(matrix,box.center,box.extent,near_);
                };
#ifdef CITROGX_HD_CHECK_PAIRS
                if (check != Check::Everything)
#endif
                if (!inside(m[count]->m[0]) && (moments_ == 1 || !inside(m[count]->m[1]))) continue;
            }
            if (notes && count_.draws < kNotes) {
                const float z = std::fabs(m[count]->m[0].m[2][3]);
                ++gNoteDepths[std::min(unsigned(z / 1000), 15u)], gNoteDepths[16] = s.indexCount / 3 / most, gNoteDepths[17] = most;
            }
            ++count;
        }
        if (!count) break;
        switches(state & Odd);
        palette(m, count, state & Differs);
        indexed(place.indices, s.indexCount / most * count, false);
    }
    }
}

// The finest map that holds all of something around a place.
Painter::SunSource Painter::sourceOf(const Matrix& at, float around) const {
    if (isClose_) return SunSource::Close;
    unsigned last = unsigned(finest());
    for (unsigned n = last; n < kSunLevels; ++n) {
        const shadow::Map& m = *level_[n];
        if (!m.known) continue;
        last = n;
        const float r = around / (2 * m.reach);
        bool holds = true;
        for (unsigned a = 0; a < 2; ++a) {
            const float* const v = m.look.m[a];
            const float x = v[0] * at.m[0][3] + v[1] * at.m[1][3] + v[2] * at.m[2][3] + v[3];
            holds &= x - r >= m.low[a] && x + r <= m.high[a];
        }
        if (holds) break;
    }
    return SunSource(last);
}

// A large shape of the step's own, like the sea: each triangle reads the finest map that holds it.
bool Painter::batchByMap(const BatchEntry& e, u32* rest) {
    const Pose& pose = *e.pose;
    if (pose.eye || !e.indices || e.count < 96 || e.count % 3 || !grouped_.begin) return false;
    unsigned last = 0;
    for (u32 i = 0; i < e.count; ++i) last = std::max<unsigned>(last, e.indices[i]);
    if (grouped_.capacity - grouped_.used < e.count * 2 + 6 * 32) return false;
    static constexpr float zero[3]{};
    SunWindows maps;
    windowsOf(pose.now[0], zero, maps);
    if (!maps.count) return false;
    rowSource_.resize(last + 1);
    const auto* corner = static_cast<const u8*>(e.vertices);
    for (unsigned i = 0; i <= last; ++i, corner += e.stride) {
        float p[3];
        std::memcpy(p, corner, sizeof p);
        unsigned n = 0;
        while (n + !rest < maps.count && !maps.window[n].holds(p)) ++n;
        rowSource_[i] = u8(n);
    }
    const auto of = [&](u32 i) { return std::max(rowSource_[e.indices[i]], std::max(rowSource_[e.indices[i + 1]], rowSource_[e.indices[i + 2]])); };
    u32 count[5]{};
    for (u32 i = 0; i < e.count; i += 3) count[of(i)] += 3;
    u16 *start[5], *at[5];
    for (unsigned n = 0; n < maps.count + !!rest; ++n) {
        start[n] = at[n] = reinterpret_cast<u16*>(grouped_.begin + grouped_.used);
        grouped_.used += (count[n] * 2 + 31) & ~std::size_t(31);
    }
    for (u32 i = 0; i < e.count; i += 3) {
        u16*& to = at[of(i)];
        to[0] = e.indices[i], to[1] = e.indices[i + 1], to[2] = e.indices[i + 2];
        to += 3;
    }
    for (unsigned n = 0; n < maps.count; ++n) {
        if (!count[n]) continue;
        if (!w_->room(kGroupRoom + 96)) { count_.overflow = true; break; }
        sunFrom(maps.source[n]);
        indexed(device::physical(start[n]), count[n], false);
    }
    if (rest) *rest = count[maps.count];
    return true;
}

void Painter::batch(const BatchEntry& e) {
    static constexpr float step[2]{1, 1}, origin[3]{};
    Front spare;
    u8 state = 0;
    const Front* m = inFront(*e.pose, 0, spare, state);
    const Behind* const behind = e.surface->sunlit ? e.behind : nullptr;
    struct Again {                   // The next one lies where it is drawn
        Painter& p;
        bool on;
        ~Again() { if (on) p.further_ = 1, p.ground_[0] = p.ground_[1] = p.ground_[2] = 0, p.last_ = nullptr; }
    } again{*this, behind != nullptr};
    if (behind) {
        const Matrix& eye = e.pose->now[0];
        for (unsigned r = 0; r < 3; ++r) ground_[r] = eye.m[r][0] * behind->up[0] + eye.m[r][1] * behind->up[1] + eye.m[r][2] * behind->up[2];
        further_ = behind->further, last_ = nullptr;
    }
    stirs_ = stands_ = !e.surface->sunlit;    //  The shadow of a person that lies on the ground reads no shadows of what moves
    light_ = lit_ = unlit_ = sheet_ = strong_ = false;
    const auto prepare = [&] {
        surface(*e.surface, step, true);
        if (measures_) measured(*e.surface, *e.pose, 0, origin);
        switches(state & Odd);
        motion(e.flags & ShapeMovement);
        vertices(device::physical(e.vertices), e.flags, e.stride);
        palette(&m, 1, state & Differs);
    };
    if (e.surface->water && hd_.reach > 0 && fixed_.sun && cellX_ < 0) {
        water_ = true, last_ = nullptr;
        prepare();
        u32 rest = 0;
        const bool done = sunny_ && batchByMap(e, &rest);
        water_ = false, last_ = nullptr;
        if (done) {
            if (!rest) return;
            const u32 at = device::physical(grouped_.begin + grouped_.used - ((rest * 2 + 31) & ~std::size_t(31)));
            prepare();
            return indexed(at, rest, false);
        }
    }
    prepare();
    if (sunny_ || sunlit_) {
        if (sunny_ && batchByMap(e)) return;
        float first[3], at[3];
        std::memcpy(first, behind ? static_cast<const void*>(behind->at) : e.vertices, sizeof first);
        apply(e.pose->now[0], first, at);
        Matrix place = kUnit;
        for (unsigned i = 0; i < 3; ++i) place.m[i][3] = at[i];
        sunFrom(e.pose->eye ? finest() : sourceOf(place, 100));
    }
    if (e.indices) return indexed(device::physical(e.indices), e.count, false);
    switch (e.primitive) {
    case Primitive::Triangles: arrays(0, e.count); break;
    case Primitive::Strip: arrays(0x100, e.count); break;
    case Primitive::Fan: arrays(0x200, e.count); break;
    case Primitive::Quads:
        for (u32 done = 0; done < e.count; done += 4 * kQuads) {
            const u32 part = std::min<u32>(e.count - done, 4 * kQuads);
            if (!w_->room(kGroupRoom)) { count_.overflow = true; return; }
            if (done) vertices(device::physical(static_cast<const u8*>(e.vertices) + done * e.stride), e.flags, e.stride);
            indexed(device::physical(fixed_.quads), part / 4 * 6, false);
        }
        break;
    }
}

void Painter::mistQuad(const Surface& s, const Vertex* from, unsigned count) {
    // In target coordinates, with no change to the scene camera or its pose cache.
    static constexpr float identity[4][4]{{1,0,0,0},{0,1,0,0},{0,0,1,0},{0,0,0,1}};
    static constexpr float step[2]{1, 1};
    uniforms(R_Projection, 4, identity);
    surface(s, step, true);
    switches(false);
    motion(false);
    vertices(device::physical(from ? from : fixed_.screenQuad), Vertex::kFlags, sizeof(Vertex));
    static constexpr Front unit{{kUnit, kUnit}};
    const Front* m = &unit;
    palette(&m, 1, false);
    indexed(device::physical(fixed_.quads), 6 * count, false);
    sendProjection();
    last_ = nullptr;
}


void Painter::into(const device::Target& t, const Surface& s) {
    Words& w = *w_;
    w.one(reg::PictureFlush, 1);
    target(t);
    w.one(reg::UnitConfig, 1u << 16, 4); // What was drawn last is read now
    const u32 viewport[]{float24(t.width / 2.f), float31(2.f / t.width) << 1, float24(t.height / 2.f), float31(2.f / t.height) << 1};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
    w.one(reg::ScissorMode, 0);
    last_ = nullptr;
    mistQuad(s);
}

// The end of the scene in the HD mode. The picture times 1 + its alpha is its light; that of the sky is spread over a
// twelfth of the pixels and laid over it.
void Painter::brighten(const BrightenEntry& e) {
    Words& w = *w_;
    if (cellX_ >= 0 || !fixed_.glow[device::kGlows - 1] || !w.room(22 * (kSurfaceRoom + kGroupRoom) + 1152)) return;
    using namespace hand;
    const float kept[4]{window_[0], window_[1], window_[2], window_[3]};
    const bool glow = e.glow && hd_.glow && (hd_.sky > 0 || shone_);
    scene_ = false;
    shine_ = Shine::Keep;
    const bool corners = e.glow && hd_.corners > 0;
    // The buffers hold the picture in the first 240 columns and the last 400 rows of a texture.
    static constexpr Matrix whole{{{239.f / 256, 0, 0, 0.5f / 256}, {0, 399.f / 512, 0, 112.5f / 512}}};
    const float lava = hd_.molten;   // Around lava things glow a little more
    if (glow) {
        // The Wii U's own: what no light falls on shines, the sky first of all (its materials say so). This light, as
        // light and not as a colour, is spread three times, by 4, 9 and 17 pixels of this picture, each with a colour of
        // its own: near its edge a warm one, far from it a blue one. It is added to the light of what is there. Here the
        // square of the colour is spread and laid over colours by what they lack to white. The numbers of `spreads` bring that
        // nearest to the sum of light, in eight pictures from a cave with bright water to a sky: 3 of 255 away on average, 6
        // with the Wii U's own numbers {1, .828, .454}, {.523, .575, .765}, {0, .33, 1}.
        // The sky is where the depth buffer is still empty; the rest that shines has its mark in the red. The light of a way
        // out of a room has nothing behind it: there it is the mark that counts, too.
        static constexpr auto shining = look({{fourfold(add(greenOf(Image0), blueOf(Image0))), doubled(subtract(redOf(Image0), hand::Fixed)), C0},
                                              {fourfold(add(Before, alphaOf(Image0))), keep(Before)},
                                              {fourfold(keep(Before)), keep(Before)},
                                              {timesAdd(hand::Fixed, inverse(Before), alphaOf(Before)), doubled(times(Before, redOf(Image1))), K0},
                                              {times(Image1, Before), times(Before, blueOf(Image1))},
                                              {doubled(times(Before, Image1)), fourfold(subtract(Before, hand::Fixed)), C1}});
        Surface sky = hand::surface(shining, kAsItIs);
        // How much of its light something spreads: .34 what the Wii U has no number for, a lit window, lava or a cave without a
        // sun, by its pictures with and without glow, and .9 some water and pearls. That is 2.6 times as much, and so are their
        // two marks above kNoLight.
        constexpr unsigned kNoLight = 88;
        constexpr float kOwnLight = 4.f * (kShines - kNoLight) / 255;
        for (unsigned c = 0; c < 3; ++c) sky.colors.konst[0][c] = u8(255 * .5f * kOwnLight / .65f * hd_.sky);
        sky.colors.color[0][3] = kNoLight;
        // Where many flames lie over each other the picture ends at white, though there is far more light. What shines and is
        // white all through is taken for such a place: the alpha says so, is spread along and gives the fire a halo of its own.
        sky.colors.color[1][3] = 100;
        sky.image[0] = fixed_.picture[unsigned(Copy::Depth)], sky.image[1] = fixed_.wide;
        sky.texture[0] = sky.texture[1] = &whole;
        into(device::glow(0), sky);

        static constexpr auto blur = look({{times(Image0, hand::Fixed), times(Image0, hand::Fixed), K0},
                                           {timesAdd(Image1, hand::Fixed, Before), timesAdd(Image1, hand::Fixed, Before), K1},
                                           {timesAdd(Image2, hand::Fixed, Before), timesAdd(Image2, hand::Fixed, Before), K1}});
        static constexpr auto part = look({{doubled(times(Image0, hand::Fixed)), keep(hand::Fixed), K0},
                                           {timesAdd(alphaOf(Image0), hand::Fixed, Before), keep(hand::Fixed), K1}});
        static constexpr struct { float way, colour[3]; u8 fire[3]; } spreads[]{ // Pixels from the middle to the two others
            {5.1f, {.6f, .257f, .118f}, {0, 0, 0}}, {9.f, {.46f, .561f, .546f}, {0, 60, 90}}, {17.9f, {.1f, .322f, .788f}, {10, 110, 255}}};
        Surface soft = hand::surface(blur, kAsItIs);
        for (unsigned c = 0; c < 4; ++c) soft.colors.konst[0][c] = 76, soft.colors.konst[1][c] = 90;
        for (const auto& spread : spreads) {
            for (unsigned across = 0; across < 2; ++across) {
                Matrix place[2]{kUnit, kUnit};
                for (unsigned k = 0; k < 2; ++k) place[k].m[across][3] = (k ? spread.way : -spread.way) / (across ? 400 : 240);
                for (unsigned u = 0; u < 3; ++u) soft.image[u] = fixed_.glow[across ? 2 : 0];
                soft.texture[1] = &place[0], soft.texture[2] = &place[1];
                into(device::glow(across ? 0 : 2), soft);
            }
            Surface over = hand::surface(part, &spread == spreads ? kAsItIs : hand::pixels({Factor::OneMinusDestination, Factor::One}, NoDepth));
            over.image[0] = fixed_.glow[0];
            for (unsigned c = 0; c < 3; ++c) {
                // The closest halo grows in every colour, the wider two only in blue.
                const float more = &spread == spreads ? 1 + .2f * lava : c == 2 ? 1 + .15f * lava : 1.f;
                over.colors.konst[0][c] = u8(std::min(.5f / kOwnLight * 255 * spread.colour[c] * more, 255.f));
                over.colors.konst[1][c] = spread.fire[c];
            }
            into(device::glow(1), over);
        }
    }

    // Ambient occlusion: how deep a pixel lies between its neighbours at two opposite sides. In the depth buffer a flat
    // surface rises evenly over the screen, so the mean of the two less the middle is 0 there and grows in a corner.
    // A mean far above the middle, in proportion, is something else in front of a wide view and no corner: from a
    // twentieth on it is taken off again.
    // Of the 24 bits the middle eight tell enough, but nearer than 256 units they start again at 0, and something near
    // looks as far as the sea behind it. So the depth is first read into a small image of its own, 1 from there on, and
    // so near is taken for in front of the view. The same goes for persons, things and what shines, however far they are:
    // the Wii U shows no dark ring around them on the ground and no dirt on their faces. That image also ends where the
    // picture ends; beside the picture the depth buffer holds what other pictures left there.
    if (corners) {
        constexpr Arg high = greenOf(Image0), middle_ = blueOf(Image0);
        static constexpr auto range = look({{fourfold(keep(high)), subtract(redOf(Image0), hand::Fixed), C0},
                                            {fourfold(keep(Before)), fourfold(keep(Before))},
                                            {fourfold(keep(Before)), fourfold(keep(Before))},
                                            {fourfold(keep(Before)), fourfold(keep(Before))},
                                            {add(Before, middle_), keep(Before)},
                                            {add(Before, alphaOf(Before)), keep(hand::Fixed), Full}});
        Surface clean = hand::surface(range, kAsItIs);
        clean.image[0] = fixed_.picture[unsigned(Copy::Depth)];
        clean.texture[0] = &whole;
        clean.colors.color[0][3] = kPerson - 4;
        into(device::glow(3), clean);

        // Red gets the shade. Green takes the depth along through the smoothing: it carries the shade of a thing over its
        // outline, and there the smoothed depth tells that it is not the ground's or the sea's own.
        static constexpr auto depth = look({{times(Image0, hand::Fixed), keep(hand::Fixed), C0}});
        Surface both = hand::surface(depth, kAsItIs);
        both.image[0] = fixed_.glow[3];
        both.colors.color[0][1] = 255;
        into(device::glow(0), both);

        static constexpr auto hollow = look({{mix(blueOf(Image0), blueOf(Image1), hand::Fixed), mix(blueOf(Image0), blueOf(Image1), hand::Fixed), all(P_Eighth + 4)},
                                             {fourfold(subtract(Before, blueOf(Image2))), times(Before, hand::Fixed), C1},
                                             {fourfold(subtract(Before, hand::Fixed)), fourfold(subtract(Before, blueOf(Image2))), C0},
                                             {keep(Before), fourfold(keep(Before))},
                                             {subtract(Before, alphaOf(Before)), keep(hand::Fixed), Full},
                                             {times(Before, hand::Fixed), keep(hand::Fixed), C2}});
        constexpr float kWide = 3;   // Texels of the small image, of some 1.7 pixels: whole ones, never between two depths
        for (unsigned pass = 0; pass < 2; ++pass) {
            Surface deep = hand::surface(hollow, hand::pixels(Added, NoDepth));
            for (unsigned u = 0; u < 3; ++u) deep.image[u] = fixed_.glow[3];
            Matrix place[2]{kUnit, kUnit};
            for (unsigned k = 0; k < 2; ++k) place[k].m[pass][3] = (k ? kWide : -kWide) / (pass ? 256 : 128);
            deep.texture[0] = &place[0], deep.texture[1] = &place[1];
            for (unsigned c = 0; c < 4; ++c) deep.colors.color[0][c] = 4, deep.colors.color[1][c] = 243;
            deep.colors.color[2][0] = std::int16_t(hd_.corners * 255);
            into(device::glow(0), deep);
        }

        static constexpr auto smooth = look({{times(Image0, hand::Fixed), times(Image0, hand::Fixed), K0},
                                             {timesAdd(Image1, hand::Fixed, Before), timesAdd(Image1, hand::Fixed, Before), K1},
                                             {timesAdd(Image2, hand::Fixed, Before), timesAdd(Image2, hand::Fixed, Before), K1}});
        for (unsigned pass = 0; pass < 2; ++pass) {
            Surface soft = hand::surface(smooth, kAsItIs);
            for (unsigned c = 0; c < 4; ++c) soft.colors.konst[0][c] = 95, soft.colors.konst[1][c] = 80;
            Matrix place[2]{kUnit, kUnit};
            for (unsigned k = 0; k < 2; ++k) place[k].m[pass][3] = (k ? 1.4f : -1.4f) / (pass ? 128 : 64);
            for (unsigned u = 0; u < 3; ++u) soft.image[u] = fixed_.glow[pass ? 2 : 0];
            soft.texture[1] = &place[0], soft.texture[2] = &place[1];
            into(device::glow(pass ? 0 : 2), soft);
        }
    }

    w.one(reg::PictureFlush, 1);
    target(device::screen());
    w.one(reg::UnitConfig, 1u << 16, 4);
    last_ = nullptr;
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    w.one(reg::ScissorMode, 0);
    if (hd_.gain > 0 || corners) {   // Corners are dark where the sun does not reach: its share stays
        static constexpr auto one = look({{keep(hand::Fixed), keep(hand::Fixed), Full}});
        // The shade, less by what the smoothed depth is nearer or further than the pixel's own, and none where the sun
        // shines: on the Wii U only the light of the air knows corners. The picture's own alpha is read before its pixel
        // is written.
        static constexpr auto shaded = look({{fourfold(subtract(greenOf(Image0), Image1)), fourfold(subtract(blueOf(Image1), greenOf(Image0)))},
                                             {add(Before, alphaOf(Before)), fourfold(keep(Image2))},
                                             {subtract(redOf(Image0), Before), keep(Before)},
                                             {times(Before, inverse(alphaOf(Before))), keep(Before)},
                                             {keep(inverse(Before)), keep(hand::Fixed), Full}});
        static constexpr auto times1 = hand::surface(one, hand::pixels({Factor::Destination, Factor::DestinationAlpha}, {Factor::Zero, Factor::Zero}, NoDepth));
        Surface light = times1;
        static constexpr Matrix same{{{240.f / 256, 0, 0, 0}, {0, 400.f / 512, 0, 112.f / 512}}};
        if (corners) {
            light.look = &shaded;
            light.image[0] = fixed_.glow[0], light.image[1] = fixed_.glow[3], light.image[2] = fixed_.picture[unsigned(Copy::Sharp)];
            light.texture[2] = &same;
        }
        mistQuad(light);
    }
    if (glow) {
        // At most this much of it. What stands before a bright sky has that light from all sides, and a bird in the middle
        // of it all but vanished: more than one in ten of its contrast has to be left.
        // Light adds up as light: a weak glow on dark rock shows more than its share as a colour. Around lava, where nothing
        // else is bright, one sees that, so there a part of s (1 - s) comes on top: most at the halo's outer half.
        static constexpr auto spread = look({{times(Image0, inverse(Image0)), keep(hand::Fixed), Nothing},
                                             {timesAdd(Before, hand::Fixed, Image0), keep(hand::Fixed), C1},
                                             {subtract(hand::Fixed, Before), keep(hand::Fixed), C0},
                                             {subtract(hand::Fixed, Before), keep(hand::Fixed), C0}});
        Surface over = hand::surface(spread, hand::pixels({Factor::OneMinusDestination, Factor::One}, NoDepth));
        over.image[0] = fixed_.glow[1];
        static constexpr float softer[3]{.25f, .5f, .5f};
        for (unsigned c = 0; c < 3; ++c) over.colors.color[1][c] = std::int16_t(255 * softer[c] * lava);
        for (unsigned c = 0; c < 4; ++c) over.colors.color[0][c] = hd_.glow;
        mistQuad(over);
    }
    hd_ = Hd{};                      // What follows is drawn as it is
    window(kept[0], kept[1], kept[2], kept[3]);
    clip(scissor_);
}

void Painter::mist(const BatchEntry& e) {
    // The field is only valid for the whole view. Preserve the direct path
    // for other viewports, including original-aspect comparisons.
    if (!fixed_.mist || cellX_ >= 0 || window_[0] != 0 || window_[1] != 0 ||
        window_[2] != device::kScreenWidth || window_[3] != device::kScreenHeight ||
        !w_->room(3 * (kSurfaceRoom + kGroupRoom) + 192)) {
        batch(e);
        return;
    }
    Words& w = *w_;
    const auto& t = device::mist();
    w.one(reg::PictureFlush, 1);
    target(t);
    const u32 viewport[]{float24(t.width / 2.f), float31(2.f / t.width) << 1,
                         float24(t.height / 2.f), float31(2.f / t.height) << 1};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
    w.one(reg::ScissorMode, 0);
    last_ = nullptr;
    static constexpr auto zero = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::Nothing}});
    static constexpr auto clear = hand::surface(zero, hand::pixels(hand::Opaque, hand::NoDepth));
    mistQuad(clear);

    // Accumulate source-over into transparent black in the original order.
    // The field contains premultiplied RGB and the coverage of all layers.
    Surface fog = *e.surface;
    fog.pixel.blend = blendWord(Factor::SourceAlpha, Factor::OneMinusSourceAlpha,
                                Factor::One, Factor::OneMinusSourceAlpha);
    fog.pixel.depth |= kWriteAlpha;
    BatchEntry clouds = e;
    clouds.surface = &fog;
    batch(clouds);

    w.one(reg::PictureFlush, 1);
    target(device::screen());
    w.one(reg::UnitConfig, 1u << 16, 4);
    last_ = nullptr;
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    clip(scissor_);
    static constexpr auto image = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Image0)}});
    Surface overlay = hand::surface(image, hand::pixels({Factor::One, Factor::OneMinusSourceAlpha}, hand::NoDepth));
    overlay.image[0] = fixed_.mist;
    mistQuad(overlay);
}

// A fill and copies are jobs for other parts of the GPU, but the list would end before each, and every job waits its turn
// (device.cpp). Drawn, they cost about the same.

// The start of a picture: one colour, depth 0, which is the far plane, no marks.
void Painter::empty(u32 rgba) {
    shone_ = false, scene_ = true;
    static constexpr auto one = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::C0}});
    native::PixelState all = kAsItIs;
    all.depth = native::depthWord(Compare::Always, kWriteColor | kWriteAlpha | kWriteDepth);
    Surface s = hand::marked(hand::surface(one, all), Marks::Number, 0);
    for (unsigned c = 0; c < 4; ++c) s.colors.color[0][c] = u8(rgba >> (24 - 8 * c));
    Words& w = *w_;
    const auto& t = device::screen();
    const u32 viewport[]{float24(t.width / 2.f), float31(2.f / t.width) << 1, float24(t.height / 2.f), float31(2.f / t.height) << 1};
    static constexpr u32 far[2]{};
    const u32 usual[2]{float24(-1), 0};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
    // The shadow passes leave a scissor in shadow-map coordinates. In
    // particular the close map would clear only a corner of the
    // rotated LCD, leaving colour, depth and stencil from the last frame.
    w.one(reg::ScissorMode, 0);
    w.run(reg::DepthMapScale, far, 2);
    mistQuad(s);
    w.run(reg::DepthMapScale, usual, 2);
}

// Copies the picture so far, a pixel for a pixel, or the mean of four for the small copy. False: there is no room.
bool Painter::drawCopy(unsigned copy) {
    Words& w = *w_;
    if (cellX_ >= 0 || !w.room(2 * (kSurfaceRoom + kGroupRoom) + 192)) return false;
    static constexpr auto image = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Image0)}});
    static constexpr auto solid = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Fixed), hand::C0}});
    // The small one is shown as an image without alpha.
    Surface s = hand::surface(Copy(copy) == Copy::Soft ? solid : image, kAsItIs);
    s.colors.color[0][3] = 255;
    s.image[0] = fixed_.picture[copy];
    const auto& t = device::copyTarget(copy);
    w.one(reg::PictureFlush, 1);
    target(t);
    w.one(reg::UnitConfig, 1u << 16, 4);
    const u32 viewport[]{float24(t.width / 2.f), float31(2.f / t.width) << 1, float24(t.height / 2.f), float31(2.f / t.height) << 1};
    w.run(reg::ViewportWidth, viewport, 4);
    w.one(reg::ViewportPlace, 0);
    // The picture lies at the beginning of the texture's memory, which is its upper end.
    const u32 rows = device::kScreenWidth * t.height / 512;
    const u32 clip_[3]{3, u32(t.height - rows) << 16, u32(t.height - 1) << 16 | (t.width - 1u)};
    w.run(reg::ScissorMode, clip_, 3);
    last_ = nullptr;
    mistQuad(s);
    w.one(reg::PictureFlush, 1);
    target(device::screen());
    w.one(reg::UnitConfig, 1u << 16, 4); // The image changed under its address
    last_ = nullptr;
    window(window_[0], window_[1], window_[2], window_[3]);
    clip(scissor_);
    return true;
}

// Ends the list so far; the next one goes on with the state that this one leaves.
void Painter::endList(unsigned copy) {
    sync();
    endOne(0, copy);
    if (other_) endOne(1, copy);
    synced();
}
void Painter::endOne(unsigned which, unsigned copy, const ReadEntry* read) {
    Words& w = which ? *other_ : *w_;
    Count& count = which ? otherCount_ : count_;
    u32*& start = which ? otherStart_ : listStart_;
    w.one(reg::PictureFlush, 1);
    w.one(reg::PictureInvalidate, 1);
    if (copy == device::kNoCopy) w.one(reg::EarlyDepthClear, 1);
    w.finish();
    count.part[count.parts++] = {start, std::size_t(w.at() - start), copy, read ? read->to : nullptr, read ? read->first : u16(0), read ? read->columns : u16(0)};
    start = w.at();
}

// Whether something that is drawn after a copy shows it, up to the next copy of its kind.
#ifndef WW_PAINTER_OLD
bool shows(const CopyEntry& c) {
    const Surface* before = nullptr;
    for (const Entry* e = c.next; e; e = e->next) {
        const Surface* s = nullptr;
        if (e->kind == Kind::Mesh || e->kind == Kind::Copies) s = static_cast<const MeshEntry*>(e)->surface;
        else if (e->kind == Kind::Batch) s = static_cast<const BatchEntry*>(e)->surface;
        else if (e->kind == Kind::Copy && static_cast<const CopyEntry*>(e)->copy == c.copy) return false;
        if (!s || s == before) continue;
        before = s;
        for (unsigned u = 0; u < 3; ++u)
            if (s->look->unit[u] != U_None && s->image[u] && s->image[u]->flags & ImageFrame && s->image[u]->picture == u8(c.copy)) return true;
    }
    return false;
}
#endif

const Entry* Painter::copy(const CopyEntry& c, bool consecutive) {
    if (!c.looked) c.shown = shows(c), c.looked = true;
    if (!c.shown && !c.keep) return nullptr;
    // The buffer's columns run up the screen and its rows to the left, the lowest row in memory being the screen's
    // right edge. Behind the picture's upper and right edge the image holds nothing: a half-size copy ends a screen
    // pixel earlier there, so that the linear filter does not reach over.
    const float width = float(device::kScreenWidth), height = float(device::kScreenHeight), rim = c.copy == Copy::Soft ? 1.f : 0.f;
    const float across = (width - rim) / width / 512, up = (height - rim) / height / 256;
    covers_[unsigned(c.copy)] = {(height - rim) / 256 - c.y * up, -c.height * up, 1 - c.x * across, -c.width * across,
                                 (height - std::max(rim, 0.5f)) / 256, 1 - (width - std::max(rim, 0.5f)) / 512, c.width, c.height};
    // The depth itself can be read where nothing changes it: what shows it only compares (m_Do_graphic.cpp, drawFar).
    // Next to a sun map there is no other place for it: a copy would lie in the map, so a kept one is not made.
    if (c.copy == Copy::Depth && fixed_.sun) {
        w_->one(reg::PictureFlush, 1);
        w_->one(reg::UnitConfig, 1u << 16, 4);
        return nullptr;
    }
    if (drawCopy(unsigned(c.copy))) return nullptr;
    if (std::max(count_.parts, otherCount_.parts) + 1 >= device::kMostParts) return nullptr;
    // Depth of field requests colour and depth with no draw between them.
    // Both transfers can follow one flushed list, in their original order.
    // The next list still invalidates textures after both transfers.
    static_assert(unsigned(Copy::Depth) == device::kDepthCopy);
    if (consecutive && count_.parts && count_.part[count_.parts-1].pairWith(unsigned(c.copy))) {
        if (other_) otherCount_.part[otherCount_.parts-1].pairWith(unsigned(c.copy));
        return nullptr;
    }
    endList(unsigned(c.copy));
    w_->one(reg::UnitConfig, 1u << 16, 4); // The image changes under its address
    last_ = nullptr;
    return c.next;
}

Count Painter::paint(const Record& record, bool halfway, bool first, Words& out, float previous) {
    w_ = &out;
    other_ = nullptr;
    halfway_ = halfway;
    first_ = first;
    previous_[0] = halfway ? previous : 0.f;
    previous_[1] = 0.f;
    walk(record);
    return count_;
}

void Painter::paintBoth(const Record& record, Words& halfway, Words& now, Count (&counts)[2], unsigned firstPart) {
    w_ = &halfway;
    other_ = &now;
    halfway_ = true;
    first_ = !firstPart;
    previous_[0] = float(record.pictures - firstPart - 1) / float(record.pictures);
    previous_[1] = float(record.pictures - firstPart - 2) / float(record.pictures);
    walk(record);
    counts[0] = count_;
    counts[1] = count_;              // The same but for its lists
    counts[1].parts = otherCount_.parts;
    std::copy(std::begin(otherCount_.part), std::end(otherCount_.part), counts[1].part);
    counts[1].words = otherCount_.words;
    other_ = nullptr;
}

// Asks for what the entry after this one will need, which was itself asked for one entry ago. The Old 3DS has no second
// cache: each line that nobody asked for in time is some sixty cycles of waiting, and a mesh reads about fifteen.
static void askFor(const Entry* next) {
    const auto ask = [](const void* at, unsigned lines) {
        if (!at) return; // The last entry has no successor to prefetch.
        for (unsigned i = 0; i < lines; ++i) __builtin_prefetch(static_cast<const char*>(at) + 32 * i);
    };
    if (!next) return;
    ask(next->next, 2);
    if (next->kind == Kind::Mesh) {
        const auto& m = *static_cast<const MeshEntry*>(next);
        ask(reinterpret_cast<const Shape*>(reinterpret_cast<const u8*>(m.model) + m.model->shapes) + m.shape, 3);
        ask(m.surface, (sizeof(Surface) + 31) / 32);
        ask(m.pose, 1);
    } else if (next->kind == Kind::Batch) {
        const auto& b = *static_cast<const BatchEntry*>(next);
        ask(b.surface, (sizeof(Surface) + 31) / 32);
        ask(b.pose, 1);
    }
}

void Painter::walk(const Record& record) {
    faceCulling_ = record.faceCulling;
    softIndoors_ = record.softIndoors;
    checkJoints_=fixed_.sun && record.jointBounds;
    if (checkJoints_) {
        if (jointBoxes_.empty()) jointBoxes_.resize(1);
        jointBoxes_[0].reset(12000);
    }
    grouped_.reset(nullptr,0);
#ifndef CITROGX_HD_CHECK_PAIRS
    if (kHd && record.hd.reach>0) {
        std::size_t size=0;
        auto* available=record.spare(other_ || first_ ? 0 : 1,other_ ? 1 : record.pictures,size);
        grouped_.reset(available,size);
    }
#endif
    Words& out = *w_;
    const Count none;                // GCC 12 does not accept {} here
    count_ = otherCount_ = none;
    veils_ = record.veil, veiled_ = false;
    listStart_ = out.at();
    otherStart_ = other_ ? other_->at() : nullptr;
    synced_ = 0;
    for (Moment& m : moment_) m.view = m.half = m.back = kUnit, m.moving = false, m.vertexPart = 0;
    moments_ = 1;
    stamp_ = ++gPoseStamp;
    used_ = 0;
    fogBend_ = 0;                    // Not the curve that the list before ended with
#ifdef CITROGX_HD_CHECK_PAIRS
    if (check == Check::None)
#endif
    video_.begin(other_ ? 2 : 1);
    hd_ = record.hd;
    faceBudget_=3000;
    // Keep this selection through the HUD even when the lighting state
    // ends. An entry must always refer to the program loaded in this list.
    hdCode_ = (hd_.reach > 0 || hd_.gain > 0 || hd_.lamps) && !fixed_.hdProgram[0].empty() ? hd_.lamps ? 2 : 1 : 0;
    start(); // Also sets the initial motion and fog row for both pictures.
    blendHeld_ = 0, seen_ = 255;
    if (hd_.gain > 0) w_->one(reg::BlendColor, blendHeld_ = u32(hd_.gain * 0.45f * 255) << 24);
    if (notes) trace = {};
    if constexpr (kHd) sunlight(record);
    if (notes) trace.nearMap = count_.draws;
    if constexpr (kHd) closeSun(record);
    if (notes) trace.closeMap = count_.draws;
    empty(record.clear);
    if (notes) trace.clear = count_.draws;
    window(0, 0, device::kScreenWidth, device::kScreenHeight);
    ScissorEntry whole{};
    whole.width = device::kScreenWidth, whole.height = device::kScreenHeight;
    clip(whole);
    const Entry* afterCopy = nullptr;
    for (const Entry* e = record.first; e; e = e->next) {
        if (!out.room(kSurfaceRoom + kGroupRoom + 32)) {
            count_.overflow = true;
            break;
        }
        const unsigned before = count_.draws;
        const Entry* const source = e;
        askFor(e->next);
        const u8 seen = e->kind == Kind::Mesh || e->kind == Kind::Copies ? static_cast<const MeshEntry*>(e)->pose->seen : 255;
        if (!seen) continue;         // Only its shadow falls into the picture
        if ((gHdTry == 253 || gHdTry == 254) && (e->kind == Kind::Mesh || e->kind == Kind::Copies) && cellX_ < 0) { // A test: in pink
            const unsigned triangles = count_.triangles, draws = count_.draws;
            const auto& m = *static_cast<const MeshEntry*>(e);
            const bool all = seen == 1; // The game itself would have left it out
            if (all || veiled_) {
                loud_ = !all, last_ = nullptr, seen_ = 255;
                const Entry* const next = e->next;
                MeshEntry pink = m;
                pink.surface = &loudSurface(m.surface->pixel.cull);
                const bool sunny = sunny_;
                sunny_ = false;
                if (e->kind == Kind::Mesh) mesh(pink); else copies(pink);
                sunny_ = sunny;
                loud_ = false, last_ = nullptr;
                (void)next;
            }
            gLoudTriangles += count_.triangles - triangles, gLoudDraws += count_.draws - draws;
            if (all) continue;
        }
        if (seen != seen_) seen_ = seen, last_ = nullptr;
        switch (e->kind) {
        case Kind::Camera: eye(*static_cast<const CameraEntry*>(e)->eye); break;
        case Kind::Viewport: {
            const auto& v = *static_cast<const ViewportEntry*>(e);
            window(v.x, v.y, v.width, v.height);
            break;
        }
        case Kind::Scissor: clip(*static_cast<const ScissorEntry*>(e)); break;
        case Kind::Mesh: {
            const auto& m = *static_cast<const MeshEntry*>(e);
            if (m.actor != actor_) actor_ = m.actor, last_ = nullptr;
            isClose_ = kHd && actor_ && close_.known && isClose(m);
            if (const auto pick = isClose_ ? SunSource::Close : finest(); pick != sunPick_) sunPick_ = pick, last_ = nullptr;
            const unsigned had = count_.triangles;
            const bool round = isBody(*m.surface);
            if (round) body(m);
            else if (kHd && full(m)) inTwo(m);
            else mesh(m);
            if (count_.triangles > had && !round && shinesThrough(*m.surface) && w_->room(kSurfaceRoom + kGroupRoom)) {
                marking_ = true, last_ = nullptr;
                mesh(m);
                marking_ = false, last_ = nullptr;
            }
            if constexpr (kHd) if (hd_.lamps && count_.triangles > had) lamps(m);
            break;
        }
        case Kind::Copies: {
            const auto& row=*static_cast<const MeshEntry*>(e);
            // The preceding actor does not own this vegetation. Let the
            // terrain cast on the blades without sampling the blade itself.
            plantPass_=cellX_<0 && hd_.reach>0 && row.surface->pixel.blend==kCover;
            if (plantPass_ && actor_) actor_=false, last_=nullptr;
            isClose_ = false;
            if (sunPick_ != finest()) sunPick_ = finest(), last_ = nullptr;
            copies(row);
            if (plantPass_) plantPass_ = false, last_ = nullptr;
            break;
        }
        case Kind::Batch:
            if (!sound(*static_cast<const BatchEntry*>(e))) break;
            if (sunPick_ != finest()) sunPick_ = finest(), last_ = nullptr;
            batch(*static_cast<const BatchEntry*>(e));
            if (shinesThrough(*static_cast<const BatchEntry*>(e)->surface) && w_->room(kSurfaceRoom + kGroupRoom)) {
                marking_ = true, last_ = nullptr;
                batch(*static_cast<const BatchEntry*>(e));
                marking_ = false, last_ = nullptr;
            }
            break;
        case Kind::Brighten: if constexpr (kHd) brighten(*static_cast<const BrightenEntry*>(e)); break;
        case Kind::Mist: if (sound(*static_cast<const BatchEntry*>(e))) mist(*static_cast<const BatchEntry*>(e)); break;
        case Kind::Copy: afterCopy = copy(*static_cast<const CopyEntry*>(e), e==afterCopy); break;
        case Kind::Read: {
            if (previous_[1] != 0) break; // No CPU readback from the first two interpolated poses.
            // Of the step itself, so only in the other list where there are two.
            const auto* read = static_cast<const ReadEntry*>(e);
            const unsigned which = other_ ? 1 : 0;
            if ((halfway_ && !which) || (which ? otherCount_ : count_).parts + 1 >= device::kMostParts) break;
            sync();
            endOne(which, read->columns ? device::kReadDepth : device::kRead, read);
            break;
        }
        case Kind::Silhouette: e = silhouette(*static_cast<const SilhouetteEntry*>(e)); break;
        }
        if (notes)
            for (unsigned d = before; d < std::min(count_.draws, kNotes); ++d) notes[d] = source;
    }
#ifdef CITROGX_HD_CHECK_COPIES               // Of the finished picture, which device.cpp then compares with them
    for (unsigned c = 0; c < device::kCopies; ++c) drawCopy(c);
#endif
    if (other_ && cellX_ >= 0) synced(), cellX_ = -1; // It ended for want of room
    endList(device::kNoCopy);
    count_.words = unsigned(out.size());
    if (other_) otherCount_.words = unsigned(other_->size());
    if (grouped_.used) device::flush(grouped_.begin,grouped_.used);
}

} // namespace render
