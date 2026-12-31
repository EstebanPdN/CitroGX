// What the sun sees: the maps of sun_map.hpp, how they are kept, and which of them a mesh reads.
#include "painter.hpp"
#include "render/hand.hpp"

#include <iterator>
#include <3ds.h>
#include <utility>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>

namespace render {
extern unsigned gHdSun[8], gHdDynamic[20];
// A test (the plan's word "plainmaps"): an emulator that draws finer than the console keeps pictures that fine until the
// processor writes them. With this it writes the maps, and they show what the console shows.
bool gPlainMaps;

using namespace native;
using shadow::kThings;

namespace {

// Half of the width in the world, half of the depth, how much nearer to the sun the middle of the depth is, and how far
// the player and the sun (as an angle) may go before the map follows. A forest on a cliff 5500 high stands 8500 from the
// ground it darkens in the afternoon, and further yet when the sun is lower: nothing of it may be cut off. Each is as fine as the screen where it begins. Finer ones look no better and are slow to read: a map of
// 1024 pixels cost the New 3DS 5 ms more in each picture.
// `read`: so far from the person each is read, less than it reaches wherever the person may be before its successor is there.
// This window goes along step by step. Where all of a map was read, a whole strip of the ground became sharp at once each
// time a map was exchanged.
struct Level { float reach, deep, ahead, drift, turn, read; };
constexpr Level kLevel[]{
    {660, 11000, 3500, 110, .0044f, 535},
    {1700, 11000, 3500, 280, .0066f, 1330},
    {4400, 13000, 3000, 700, .0100f, 3500},
    {11000, 17000, 3000, 1800, .0200f, 9080},
};
// In a room, in place of the second one. Most rooms are 3000 to 5000 wide: with the third one, whose pixels are 17 units
// wide, the edges of all shadows on the floor had steps as large as a foot.
constexpr Level kRoom{1400, 11000, 3500, 230, .0100f, 1080};
constexpr float kRoomLeast = 900, kRoomMost = 1800; // Half of the width of one that holds all of a room
// With a boss in a room the map is laid over it and the person, and stays there until one of them comes out: what lies outside
// of it is in the light, and that was half of a boss, in bright strips. So much is left around them, and so large it may be.
constexpr float kAroundBroad = 300, kBroadMost = 2700, kNearPerson = 400;
constexpr const Level& levelOf(unsigned n, bool walled) { return walled && n == 1 ? kRoom : kLevel[n]; }
// The edges of these become soft in a room (shadow_soften.hpp).
constexpr bool isSoft(unsigned n) { return n == 1 || n == 2; }
constexpr unsigned kDrawnFor = 4;    // Steps until the GPU has surely drawn a map
constexpr unsigned kStirred = 3;     // So many of them also show what moves
constexpr u16 kSide = 512, kPieceHigh = 256;
constexpr std::size_t kBytes = kSide * kSide * 4;
constexpr unsigned kLeftOver = 3 * 1024 * 1024; // Of the memory that everything shares

constexpr auto kOne = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::Full}});
constexpr auto kCopy = hand::look({{hand::keep(hand::Image0), hand::keep(hand::Image0)}});
constexpr PixelState kAsIs{alphaWord(Compare::Always, 0), kBlending, kNoBlend, 0, kWriteColor | kWriteAlpha, 0};
constexpr auto kBright = hand::surface(kOne, kAsIs);
constexpr auto kCopied = hand::surface(kCopy, kAsIs);
// The same, and holes are closed on the way. Two meshes that meet have the same corners there, but each its own origin, and
// the GPU rounds them each in its way: here and there the middle of a pixel lay in neither. Outside, a row of bright dots
// ran over the ground in the shade of a cliff. A pixel that lies far behind both of two opposite neighbours gets the
// one's: aslant, for walls and floors run along the lines of the map. The coarse part of the depth decides, `kFar` steps
// of 1/256 of it: 170 units and more.
constexpr native::Look kMend = [] {
    using namespace hand;
    constexpr Arg here = alphaOf(Image0);  // The high byte
    return look({{fourfold(subtract(here, alphaOf(Image1))), fourfold(subtract(here, alphaOf(Image2))), C0},
                 {fourfold(subtract(Before, hand::Fixed)), fourfold(subtract(Before, hand::Fixed)), C0},
                 {fourfold(keep(Before)), fourfold(keep(Before))},
                 {fourfold(keep(Before)), fourfold(keep(Before))},
                 {times(Before, alphaOf(Before)), times(Before, redOf(Before))}, // Now all of it or nothing
                 {mix(Image0, Image1, Before), mix(Image0, Image1, Before)}});
}();
constexpr int kFar = 2;

// The scene from the sun, 0 to 1, as an eye.
Eye eyeOf(const Matrix& m) {
    Eye e{};
    for (unsigned r = 0; r < 3; ++r)
        for (unsigned c = 0; c < 4; ++c) e.view.m[r][c] = r == 2 ? -m.m[2][c] : 2 * m.m[r][c] - (c == 3 ? 1.f : 0.f);
    for (unsigned n = 0; n < 4; ++n) e.projection[n][n] = 1;
    return e;
}

bool solid(const MeshEntry& m) {
    const PixelState& p = m.surface->pixel;
    return !m.pose->eye && p.blend == kCover && p.depth & kWriteDepth && p.depth & kWriteColor;
}

// Shadows come from the front of things, as on the Wii U: the sun shines into rooms through the backs of their walls. Where a
// lid of rock keeps it out there it does here, too (Hd::Lid), and what throws none there is marked (pack_hd_lids.py).
bool idle(const MeshEntry& m) {
    const Shape& s = reinterpret_cast<const Shape*>(reinterpret_cast<const u8*>(m.model) + m.model->shapes)[m.shape];
    return s.flags & ShapeIdle;
}

} // namespace

// What throws shadows by the maps: neither the small pictures between the entries nor what has an outline of its own,
// which is that much finer.
class Painter::Casters {
public:
    explicit Casters(const Record& record) {
        bool inside = false;
        for (auto* e = record.first; e && e->kind != Kind::Brighten; e = e->next) {
            if (e->kind == Kind::Silhouette) inside = static_cast<const SilhouetteEntry*>(e)->number != kSilhouettes;
            if (!inside || e->kind != Kind::Mesh || count_ >= std::size(outlined_)) continue;
            const auto* pose = static_cast<const MeshEntry*>(e)->pose;
            if (std::find(outlined_, outlined_ + count_, pose) == outlined_ + count_) outlined_[count_++] = pose;
        }
    }
    enum Kind_ { None, Still, Tree, Moving };
    // To be asked for every entry in turn. Grass and flowers throw no shadow, as on the Wii U.
    Kind_ of(const Entry* e) {
        if (e->kind == Kind::Silhouette) small_ = static_cast<const SilhouetteEntry*>(e)->number != kSilhouettes;
        if (small_ || (e->kind != Kind::Mesh && e->kind != Kind::Copies)) return None;
        const auto& m = *static_cast<const MeshEntry*>(e);
        if (!solid(m)) return None;
        if (m.pose->vegetation) return Tree;
        if (e->kind == Kind::Copies) return None;
        if (m.pose->still) return Still;
        return !idle(m) && std::find(outlined_, outlined_ + count_, m.pose) == outlined_ + count_ ? Moving : None;
    }
private:
    const Pose* outlined_[kSilhouettes * 8];
    unsigned count_{};
    bool small_{};
};

// Draws into a sun's image from now on, between these pixels.
void Painter::sunWindow(const device::Target& t, const u32 (&from)[2], const u32 (&to)[2]) {
    w_->one(reg::PictureFlush, 1);
    target(t);
    w_->one(reg::UnitConfig, 1u << 16, 4);
    cellX_ = 0, cellY_ = int(t.height) - int(kSilhouetteSize);
    window(0, 0, float(t.width), float(t.height));
    sunScissor(from, to);
    last_ = nullptr;
}
void Painter::sunScissor(const u32 (&from)[2], const u32 (&to)[2]) {
    const u32 inside[3]{3, from[1] << 16 | from[0], to[1] << 16 | to[0]};
    w_->run(reg::ScissorMode, inside, 3);
}

// The memory for the maps stays for good once the HD mode has shown a sun.
bool Painter::layMaps() {
    if (laid_) return maps_[0].place;
    laid_ = true;
    if (device::silhouettes().width != kSide) return false; // No place for a piece
    const auto lay = [&](native::Image& image) -> u8* {
        auto* const place = static_cast<u8*>(device::sunMemory(kBytes, kLeftOver));
        if (!place) return nullptr;
        image = *fixed_.sun;
        image.width = image.height = kSide;
        image.widthLog2 = image.heightLog2 = 9;
        image.dataSize = kBytes;
        image.data = std::int32_t(place - reinterpret_cast<u8*>(&image));
        return place;
    };
    for (unsigned n = 0; n < std::size(maps_); ++n) {
        maps_[n].place = lay(mapImage_[n]);
        maps_[n].shade = &mapImage_[n], maps_[n].size = kSide;
        if (maps_[n].place) continue;
        for (auto& m : maps_)
            if (m.place) device::releaseLinear(m.place), m.place = nullptr;
        return false;
    }
    for (unsigned n = 0; n < kSunLevels; ++n) level_[n] = &maps_[n];
    spare_ = &maps_[kSunLevels];
    // The spare one first: without it no other can have a second picture.
    for (unsigned n = 0; n <= kStirred; ++n) {
        shadow::Map& m = n ? *level_[n - 1] : *spare_;
        native::Image& image = stirImage_[n];
        if (!(m.stirPlace = lay(image))) break;
        m.stir = &image;
    }
    return true;
}

// The pose that a tree's shadow has.
const Pose& Painter::resting(const MeshEntry& e, Pose& spare) {
    const Pose& p = *e.pose;
    spare = p;
    spare.before = nullptr, spare.stamp = 0;
    if (e.kind == Kind::Mesh) spare.now = resting_.of(e.model, p.now, p.count);
    else {
        rows_.resize(p.count);
        for (unsigned i = 0; i < p.count; ++i) rows_[i] = *resting_.of(e.model, p.now + i, 1);
        spare.now = rows_.data();
    }
    return spare;
}

// Everything that stands still, for the eye and window that are set. False: the list is full.
bool Painter::castStill(const Record& record, Casters casters) {
    casting_ = true;
    bool all = true;
    for (const Entry* e = record.first; e && e->kind != Kind::Brighten; e = e->next) {
        const auto kind = casters.of(e);
        if (kind != Casters::Still && kind != Casters::Tree) continue;
        if (!w_->room(4 * (kSurfaceRoom + kGroupRoom))) { all = false; break; }
        MeshEntry m = *static_cast<const MeshEntry*>(e);
        Pose pose;
        if (kind == Casters::Tree) m.pose = &resting(m, pose);
        if (m.pose->still && idle(m)) continue;
        const auto before = count_.draws;
        if (e->kind == Kind::Mesh) mesh(m);
        else copies(m);
        if (notes) for (unsigned n = before; n < std::min(count_.draws, kNotes); ++n) notes[n] = e;
    }
    static constexpr auto kLid = hand::surface(kOne, {alphaWord(Compare::Always, 0), kBlending, kCover, 0, kWriteColor | kWriteDepth, 0});
    for (unsigned n = 0; n < hd_.lids && all; ++n) {
        if (!w_->room(kSurfaceRoom + kGroupRoom)) { all = false; break; }
        Pose place{};
        place.now = reinterpret_cast<const Matrix*>(hd_.lid[n].at), place.count = 1;
        BatchEntry e{};
        e.stride = 3 * sizeof(float), e.primitive = Primitive::Triangles;
        e.surface = &kLid, e.pose = &place;
        e.vertices = hd_.lid[n].corners, e.count = 3 * hd_.lid[n].count;
        batch(e);
    }
    casting_ = false;
    return all;
}

// One piece of a map. It is drawn in the GPU's own memory, where each pixel is read and written many times, and carried
// over: drawing straight into the common memory took five times as long. The small outlines are drawn there later.
bool Painter::piece(const shadow::Map& m, unsigned n, const Record& record, const Casters& casters) {
    const unsigned low = n * kPieceHigh;
    const device::Target scratch{device::silhouettes().color, device::sun().depth, kSide, kPieceHigh, device::sun().format};
    const u32 none[2]{0, 0}, all[2]{kSide - 1, kPieceHigh - 1};
    sunWindow(scratch, none, all);
    mistQuad(kBright);               // The rim stays bright: what lies outside of a map is in the light
    const u32 from[2]{1, low ? 0u : 1u}, to[2]{kSide - 2, kPieceHigh - (low + kPieceHigh == kSide ? 2u : 1u)};
    sunScissor(from, to);
    Eye light = eyeOf(m.drawn);
    const float part = float(kPieceHigh) / kSide, middle = 2 * float(low) / kSide + part - 1;
    light.projection[1][1] = 1 / part, light.projection[1][3] = -middle / part;
    eye(light);
    near_[0][0] = -1, near_[0][1] = 1, near_[1][0] = middle - part, near_[1][1] = middle + part;
    const bool cast = castStill(record, casters);
    if (!cast) return false;
    carry(m.place, low);
    if (m.stirPlace) carry(m.stirPlace, low);
    return true;
}

void Painter::carry(u8* to, unsigned low) {
    const u32 none[2]{0, 0}, all[2]{kSide - 1, kPieceHigh - 1u};
    const device::Target place{device::physical(to) + (kSide - low - kPieceHigh) * kSide * 4, device::sun().depth, kSide, kPieceHigh, device::sun().format};
    sunWindow(place, none, all);
    Surface whole = kCopied;
    Matrix beside[2]{kUnit, kUnit};
    {
        whole.look = &kMend;
        for (unsigned c = 0; c < 4; ++c) whole.colors.color[0][c] = 4 * (kFar - 1);
        for (unsigned k = 0; k < 2; ++k) {
            const float way = k ? 1 : -1;
            beside[k].m[0][3] = way / kSide, beside[k].m[1][3] = way / kPieceHigh;
            whole.image[1 + k] = &scratchImage_, whole.texture[1 + k] = &beside[k];
        }
    }
    native::Image& image = scratchImage_;
    image = *fixed_.sun;
    image.width = kSide, image.height = kPieceHigh;
    image.widthLog2 = 9, image.heightLog2 = 8;
    image.minFilter = image.magFilter = 0;
    image.dataSize = kSide * kPieceHigh * 4;
    image.data = std::int32_t(device::silhouettes().color - 0x18000000u + 0x1F000000u - u32(reinterpret_cast<std::uintptr_t>(&image)));
    whole.image[0] = &image;
    mistQuad(whole);
}

// The edges in the maps of a room become soft (shadow_soften.hpp), one map after the other, on the third core: a strip
// takes 4 ms there and here, and some of them in each step made pictures of a walk wait for 34 to 100 ms. The GPU works on
// earlier steps while this one is written: only after so many of them it has surely drawn the map.
namespace {
struct SoftWork {
    shadow::Soften softener;
    u8* place{};
    int highFirst{-1};               // shadow::Soften::order
    std::atomic<bool> busy{}, stop{};
    LightEvent asked{};
    Thread thread{};
    bool started{};
    std::atomic<bool> quit{};

    void join() {
        if (thread) {
            stop = true;
            quit = true;
            LightEvent_Signal(&asked);
            threadJoin(thread, U64_MAX);
            threadFree(thread);
        }
        thread = nullptr;
        started = busy = stop = quit = false;
        place = nullptr;
        highFirst = -1;
    }

    static void run(void* own) {
        SoftWork& w = *static_cast<SoftWork*>(own);
        for (;;) {
            LightEvent_Wait(&w.asked);
            if (w.quit) return;
            w.strips();
            w.busy.store(false, std::memory_order_release);
        }
    }
    bool plain{};                    // gPlainMaps
    void strips() {
        if (plain) {
            auto* const p = reinterpret_cast<volatile u32*>(place);
            GSPGPU_InvalidateDataCache(place, kBytes);
            for (std::size_t i = 0; i < kBytes / 4 && !stop.load(std::memory_order_relaxed); ++i) { const u32 v = p[i]; p[i] = v ^ 1; p[i] = v; }
            GSPGPU_FlushDataCache(place, kBytes);
            return;
        }
        constexpr unsigned kStrips = shadow::Soften::kStrips, kStrip = shadow::Soften::kStrip;
        auto* const pixels = reinterpret_cast<u32*>(place);
        GSPGPU_InvalidateDataCache(place, kBytes);
        for (unsigned n = 0; n < kStrips && highFirst < 0; ++n) highFirst = shadow::Soften::order(pixels + n * kStrip);
        if (highFirst < 0) return;   // There is nothing in it
        for (unsigned from = 0; from < kStrips && !stop.load(std::memory_order_relaxed); from = softener.at()) {
            while (softener.at() < from + 8 && !softener.done() && !stop.load(std::memory_order_relaxed)) softener.strip(pixels, highFirst);
            GSPGPU_FlushDataCache(pixels + from * kStrip, (softener.at() - from) * kStrip * 4);
        }
    }
    bool isBusy() const { return busy.load(std::memory_order_acquire); }
    bool start(u8* map) {
        if (!started) {
            started = true;
            LightEvent_Init(&asked, RESET_ONESHOT);
            thread = threadCreate(run, this, 16 * 1024, 0x32, 2, false);
        }
        if (!thread) return false;
        place = map, stop = false;
        busy.store(true, std::memory_order_release);
        LightEvent_Signal(&asked);
        return true;
    }
} gSoft;
} // namespace

// Its map is not wanted any more. The memory is free again when the third core has let go of it (`gSoft.isBusy`).
void Painter::releaseMaps() {
    gSoft.join();
    if (!laid_ || device::stalled()) return;
    for (auto& m : maps_) {
        if (m.place) device::releaseLinear(m.place);
        if (m.stirPlace) device::releaseLinear(m.stirPlace);
        m.place = m.stirPlace = nullptr;
    }
}

void Painter::softenNot() {
    if (soft_.steps > kDrawnFor) gSoft.stop = true;
    soft_ = {};
}
void Painter::softenNext() {
    if (soft_.map || gSoft.isBusy()) return;
    shadow::Map* next = nullptr;
    if (bake_.map && bake_.map->hard && bake_.next == kSide / kPieceHigh) next = bake_.map;
    for (unsigned n = 0; n < kSunLevels && !next; ++n)
        if (level_[n]->known && level_[n]->hard) next = level_[n];
    if (!next) return;
    const shadow::Map& m = *next;
    // The height of a pixel in the world, over tables and boxes: windows and roofs lie above it
    const float pixel = m.pixel(), side = m.reach - pixel / 2;
    const float height[4]{m.right[1] * (m.at[0] - side) + m.up[1] * (m.at[1] + side) + m.way[1] * (m.at[2] - m.deep) - hd_.person[1] - 90,
                          m.right[1] * pixel, -m.up[1] * pixel, m.way[1] * 2 * m.deep};
    gSoft.softener.begin(m.deep, pixel, height, shadow::Soften::softOf(pixel));
    soft_ = {next, 0};
}
void Painter::soften() {
    if (!soft_.map) return;
    if (soft_.steps < kDrawnFor && ++soft_.steps < kDrawnFor) return;
    if (soft_.steps == kDrawnFor) {
        ++soft_.steps;
        gSoft.plain = gPlainMaps && !(hd_.walled && (soft_.map == level_[1] || soft_.map == level_[2] || (soft_.map == bake_.map && isSoft(bake_.level))));
        if (gSoft.start(soft_.map->place)) return;
    } else if (gSoft.isBusy()) return;
    soft_.map->hard = false, soft_.map->copied = false; // The picture with what moves is made anew
    soft_ = {};
}

// Lays the next map of a room over all of it, if that is not too large: it stays there then, wherever the person goes.
// False: it follows the person.
bool Painter::overRoom(const Record& record, Casters casters, shadow::Map& m, float (&center)[3]) const {
    float right[3], up[3];
    shadow::stationaryGrid(hd_.way, right, up);
    const float* const axis[3]{right, up, hd_.way};
    float from[3]{1e9f, 1e9f, 1e9f}, to[3]{-1e9f, -1e9f, -1e9f};
    for (const Entry* e = record.first; e && e->kind != Kind::Brighten; e = e->next) {
        if (casters.of(e) != Casters::Still) continue;
        const auto& mesh = *static_cast<const MeshEntry*>(e);
        const auto* base = reinterpret_cast<const u8*>(mesh.model);
        const Shape& s = reinterpret_cast<const Shape*>(base + mesh.model->shapes)[mesh.shape];
        if (s.flags & ShapeSkin || s.groupCount != 1 || !(s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0)) return false;
        const auto* group = reinterpret_cast<const Group*>(base + mesh.model->groups) + s.firstGroup;
        const Matrix& world = mesh.pose->now[reinterpret_cast<const u16*>(base + mesh.model->matrixTable)[group->firstMatrix]];
        float at[3];
        apply(world, s.origin, at);
        for (unsigned a = 0; a < 3; ++a) {
            const float middle = shadow::Map::along(axis[a], at);
            float w = 0;
            for (unsigned k = 0; k < 3; ++k) w += std::fabs(axis[a][0] * world.m[0][k] + axis[a][1] * world.m[1][k] + axis[a][2] * world.m[2][k]) * s.extent[k];
            from[a] = std::min(from[a], middle - w), to[a] = std::max(to[a], middle + w);
        }
    }
    const float half = std::max(to[0] - from[0], to[1] - from[1]) / 2 * (1 + 12.f / kSide) + 10; // The rim is not read
    if (!(half > 10 && half <= (broadest_ > 0 ? kBroadMost : kRoomMost))) return false;
    m.reach = std::max(half, kRoomLeast);
    // Its middle, also in depth: in the first pictures of a place the person still stands where the last one was. By their
    // depth the whole room lay beyond the end of the map, in the shade, for as long as one stayed in it.
    for (unsigned i = 0; i < 3; ++i)
        center[i] = right[i] * (from[0] + to[0]) / 2 + up[i] * (from[1] + to[1]) / 2 + hd_.way[i] * ((from[2] + to[2]) / 2 + m.ahead);
    return true;
}

// It has all its pieces: from now on it is read.
void Painter::exchange() {
    shadow::Map*& level = level_[bake_.level];
    if (soft_.map == level) softenNot();
    level->known = false, bake_.map->known = true;
    std::swap(level, spare_);
    if (!spare_->stir) std::swap(spare_->stir, level->stir), std::swap(spare_->stirPlace, level->stirPlace);
    bake_.map = nullptr;
    ++mapStamp_;
}

// Follows the player and the sun.
void Painter::keepMaps(const Record& record, const Casters& casters) {
    // The trees that stand. Their places count, not how they lean.
    // Of the scenery it counts what there is. A room is announced (Hd::scenery) before it is drawn for the first time:
    // the map of a hall that was made in between stayed empty until someone had walked through half of it.
    u32 trees = 0, things = 0;
    {
        Casters each = casters;
        for (auto* e = record.first; e && e->kind != Kind::Brighten; e = e->next) {
            const auto kind = each.of(e);
            if (kind != Casters::Tree && kind != Casters::Still) continue;
            const auto& m = *static_cast<const MeshEntry*>(e);
            if (kind == Casters::Still) {
                things += (u32(reinterpret_cast<std::uintptr_t>(m.model)) + m.shape) * 2654435761u;
                continue;
            }
            const unsigned roots = e->kind == Kind::Copies ? m.pose->count : 1;
            for (unsigned i = 0; i < roots; ++i) {
                u32 key = u32(reinterpret_cast<std::uintptr_t>(m.model)) + m.shape;
                for (const auto& row : m.pose->now[i].m) key = (key ^ std::bit_cast<u32>(row[3])) * 16777619u;
                trees += key;
            }
        }
    }
    for (unsigned n = 0; n < hd_.lids; ++n) things += u32(reinterpret_cast<std::uintptr_t>(hd_.lid[n].corners)) * 2654435761u;
    float* const person = hd_.person;
    for (unsigned i = 0; i < 3; ++i) {
        const float went = person[i] - before_[i];
        pace_[i] = std::fabs(went) < 200 ? .85f * pace_[i] + .15f * went : 0;
        before_[i] = person[i];
    }
    float center[3];
    for (unsigned i = 0; i < 3; ++i) center[i] = person[i] + std::clamp(4 * pace_[i], -120.f, 120.f);

    // In the light's own directions: what the map of a room with a boss holds
    const bool broad = hd_.walled && broadest_ > 0;
    float from[2], to[2], side[2][3];
    if (broad) {
        shadow::stationaryGrid(hd_.way, side[0], side[1]);
        for (unsigned a = 0; a < 2; ++a) {
            const float at = shadow::Map::along(side[a], person);
            from[a] = std::min(broadFrom_[a], at - kNearPerson), to[a] = std::max(broadTo_[a], at + kNearPerson);
            constexpr float most = 2 * (kBroadMost - kAroundBroad); // Too far away: the person in any case
            if (to[a] - from[a] > most) from[a] = std::clamp((from[a] + to[a] - most) / 2, at + kNearPerson - most, at - kNearPerson), to[a] = from[a] + most;
        }
    }
    const auto holds = [&](const shadow::Map& m) {
        for (unsigned a = 0; a < 2; ++a)
            if (m.at[a] - .98f * m.reach > from[a] || m.at[a] + .98f * m.reach < to[a]) return false;
        return true;
    };
    const auto turned = [&](const shadow::Map& m) {
        const float x = hd_.way[0] - m.way[0], y = hd_.way[1] - m.way[1], z = hd_.way[2] - m.way[2];
        return std::sqrt(x * x + y * y + z * z);
    };
    unsigned unknown = 0;
    for (unsigned n = 0; n < kSunLevels; ++n) {
        shadow::Map& m = *level_[n];
        // The person is somewhere else at once. The map of a room is as good before they come: it was made anew in every
        // picture until then.
        const bool same = m.whole && m.scenery == hd_.scenery && m.trees == trees && m.things == things;
        if (m.known && !same && m.away(person) > (m.whole || m.wide ? 1.f : .6f) * m.reach) m.known = false;
        unknown += !m.known;
    }
    if (bake_.map && (bake_.map->scenery != hd_.scenery || bake_.map->trees != trees || turned(*bake_.map) > .03f)) {
        if (soft_.map == bake_.map) softenNot();
        bake_.map = nullptr;
    }
    if (scenery_ != hd_.scenery) scenery_ = hd_.scenery, waited_ = 0, resting_.forget();
    // A place is entered some steps before any of it stands. A map of nothing was read as if there were no walls, and the
    // whole floor became dark a second later. Out at sea there may be nothing for long.
    if (!things && !trees && waited_ < 40) { ++waited_; return; }
    // Made while only a part of it stood: one that is not soft yet is not worth waiting for.
    if (!bake_.map && soft_.map && soft_.steps < 3 && soft_.map->known && soft_.map->things != things && waited_ < 40) {
        waited_ += 10;               // Not for ever, where something comes and goes
        soft_.map->known = false, softenNot();
        ++unknown;
    }

    constexpr unsigned kPieces = kSide / kPieceHigh;
    // After a door a map is read as it is. It becomes soft while the picture is still dark.
    soften();
    softenNext();
    if (bake_.map && bake_.next == kPieces) {
        if (bake_.map->hard) return;
        exchange();
    }

    // The map that is most out of date is begun. False: there is none, or the memory for it is still in use.
    const auto begin = [&] {
        if (bake_.map) return bake_.next < kPieces;
        float most = 1;
        unsigned which = kSunLevels;
        for (unsigned n = 0; n < kSunLevels; ++n) {
            const shadow::Map& m = *level_[n];
            if (m.known && soft_.map == &m) continue;
            const Level& level = levelOf(n, hd_.walled);
            float need = std::max(m.whole || m.wide ? 0 : m.away(center) / level.drift, turned(m) / level.turn);
            if (n == 1 && !m.whole && (broad != m.wide || (broad && !holds(m)))) need = std::max(need, 2.f);
            if (m.scenery != hd_.scenery || m.trees != trees || m.things != things) need = std::max(need, 3.f);
            if (hd_.walled && isSoft(n) && m.softIndoors != softIndoors_) need = std::max(need, 3.f); // Another filter was chosen
            if (!m.known) need = 1e6f - float(n) + (n == unsigned(finest()) ? kSunLevels : 0); // The one that is read most comes first
            if (need > most) most = need, which = n;
        }
        if (which == kSunLevels) return false;
        const shadow::Map& old = *level_[which];
        shadow::Map& next = *spare_;
        if (gSoft.isBusy() && gSoft.place == next.place) return false; // It still lets go of it
        const Level& level = levelOf(which, hd_.walled);
        next.reach = level.reach, next.deep = level.deep, next.ahead = level.ahead;
        std::copy(old.held, old.held + 3, next.held);
        float middle[3]{center[0], center[1], center[2]};
        next.whole = hd_.walled && which == 1 && overRoom(record, casters, next, middle);
        next.wide = broad && which == 1 && !next.whole;
        if (next.wide) {
            const float half = std::max(to[0] - from[0], to[1] - from[1]) / 2 + kAroundBroad;
            next.reach = std::clamp(std::ceil(half / 200) * 200, level.reach, kBroadMost);
            for (unsigned a = 0; a < 2; ++a) {
                const float more = (from[a] + to[a]) / 2 - shadow::Map::along(side[a], person);
                for (unsigned i = 0; i < 3; ++i) middle[i] = (a ? middle[i] : person[i]) + more * side[a][i];
            }
        }
        // A step in the floor lower than this throws none: thinner than a pixel, it was a row of specks.
        next.least = hd_.walled && which == 1 ? std::max(28.f, 4 * next.pixel()) : 0;
        next.aim(hd_.way, middle);
        next.hard = false, next.copied = true; // carry() writes both pictures
        next.scenery = hd_.scenery, next.trees = trees, next.things = things;
        next.known = false, next.stirred = 0;
        bake_ = {&next, which, 0};
        ++gHdSun[2 + (which != 0)];
        return true;
    };
    // One piece for each step. Two of half the size, one in each of its pictures, took no less: their corners count.
    const auto next = [&] {
        if (!w_->room(kPieceRoom)) return false;
        // Too much for what is left of this list: again in the next one.
        if (!piece(*bake_.map, bake_.next, record, casters)) return false;
        ++gHdSun[4];
        if (++bake_.next == kPieces) {
            bake_.map->hard = gPlainMaps || (softIndoors_ && hd_.walled && isSoft(bake_.level));
            bake_.map->softIndoors = softIndoors_;
        }
        return true;
    };
    for (unsigned budget = unknown ? 2 * kPieces : 1; budget; --budget) {
        if (!begin() || !next()) break;
        if (bake_.next < kPieces) continue;
        if (bake_.map->hard && level_[bake_.level]->known) break;
        exchange();
    }
    softenNext();
}

void Painter::toScreen() {
    cellX_ = -1;
    w_->one(reg::PictureFlush, 1);
    target(device::screen());
    w_->one(reg::UnitConfig, 1u << 16, 4);
}

// What moves is drawn into a second picture of a map, and taken away again in the next step: only the few pixels that it
// covers are written. The sun sees a thing where it sees its shadow.
// In pixels of a map: near ones, then those that go farther.
static constexpr unsigned kRings = 8, kRingTriangles = 8000; // The most in one step
static constexpr float kRing = 1.5f, kRound[kRings][2]{{.75f, 0}, {-.75f, 0}, {0, .75f}, {0, -.75f}, {1.06f, 1.06f}, {-1.06f, 1.06f}, {1.06f, -1.06f}, {-1.06f, -1.06f}};
void Painter::stir(const Record& record, const Casters& casters) {
    const Eye* view = nullptr;
    for (const Entry* e = record.first; e && !view; e = e->next)
        if (e->kind == Kind::Camera) {
            const Eye& v = *static_cast<const CameraEntry*>(e)->eye;
            if (!v.flat && v.projection[3][2] <= -.5f) view = &v;
        }
    struct Thing { const MeshEntry* mesh; float middle[3], extent[3]; std::uint32_t key; unsigned triangles; }; // Its box in the world
    Thing thing[kThings];
    unsigned things = 0;
    broads_ = 0, broadest_ = 0;
    for (unsigned a = 0; a < 2; ++a) broadFrom_[a] = 1e9f, broadTo_[a] = -1e9f;
    float side[2][3];
    shadow::stationaryGrid(hd_.way, side[0], side[1]);
    Casters each = casters;
    for (const Entry* e = record.first; e && e->kind != Kind::Brighten && things < kThings; e = e->next) {
        if (each.of(e) != Casters::Moving) continue;
        const auto& m = *static_cast<const MeshEntry*>(e);
        const auto* base = reinterpret_cast<const u8*>(m.model);
        const Shape& s = reinterpret_cast<const Shape*>(base + m.model->shapes)[m.shape];
        const auto* group = reinterpret_cast<const Group*>(base + m.model->groups) + s.firstGroup;
        const auto* table = reinterpret_cast<const u16*>(base + m.model->matrixTable);
        float from[3]{1e9f, 1e9f, 1e9f}, to[3]{-1e9f, -1e9f, -1e9f};
        const auto include = [&](const Matrix& world, const float* center, const float* extent) {
            float at[3];
            apply(world, center, at);
            for (unsigned a = 0; a < 3; ++a) {
                float w = 0;
                for (unsigned k = 0; k < 3; ++k) w += std::fabs(world.m[a][k]) * extent[k];
                from[a] = std::min(from[a], at[a] - w), to[a] = std::max(to[a], at[a] + w);
            }
        };
        if (!(s.flags & ShapeSkin) && s.groupCount == 1 && (s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0))
            include(m.pose->now[table[group->firstMatrix]], s.origin, s.extent);
        else for (unsigned g = 0; g < s.groupCount; ++g)
            for (unsigned k = 0; k < group[g].matrixCount; ++k) { // How far from its joints a skin goes is not known
                static constexpr float zero[3]{}, around[3]{150, 150, 150};
                Matrix joint = kUnit;
                for (unsigned i = 0; i < 3; ++i) joint.m[i][3] = m.pose->now[table[group[g].firstMatrix + k]].m[i][3];
                include(joint, zero, around);
            }
        Thing& t = thing[things++];
        t.mesh = &m, t.triangles = s.indexCount / 3;
        t.key = 2166136261u;
        for (const void* p : {static_cast<const void*>(&s), static_cast<const void*>(m.surface->image[0]), static_cast<const void*>(m.surface->image[1])})
            t.key = (t.key ^ u32(reinterpret_cast<std::uintptr_t>(p))) * 16777619u;
        const auto note = [&](const void* p, std::size_t bytes) {
            for (const auto* w = static_cast<const u32*>(p); bytes; bytes -= 4) t.key = (t.key ^ *w++) * 16777619u;
        };
        for (unsigned g = 0; g < s.groupCount; ++g)
            for (unsigned k = 0; k < group[g].matrixCount; ++k) note(&m.pose->now[table[group[g].firstMatrix + k]], sizeof(Matrix));
        for (unsigned a = 0; a < 3; ++a) t.middle[a] = (from[a] + to[a]) / 2, t.extent[a] = (to[a] - from[a]) / 2;
        const float size = std::max({t.extent[0], t.extent[1], t.extent[2]});
        if (size <= kBroad) continue;
        if (broads_ < kBroads && std::find(broad_, broad_ + broads_, m.pose) == broad_ + broads_) broad_[broads_++] = m.pose;
        // As the light sees it: the box in the world is far wider seen from its corner
        broadest_ = std::max(broadest_, size);
        const bool skin = s.flags & ShapeSkin || s.groupCount != 1;
        for (unsigned a = 0; a < 2; ++a)
            for (unsigned g = 0; g < s.groupCount; ++g)
                for (unsigned k = 0; k < group[g].matrixCount; ++k) {
                    const auto& world = m.pose->now[table[group[g].firstMatrix + k]];
                    float at[3], w = 150;
                    for (unsigned i = 0; i < 3; ++i) at[i] = world.m[i][3];
                    if (!skin) {
                        apply(world, s.origin, at), w = 0;
                        for (unsigned i = 0; i < 3; ++i) w += std::fabs(side[a][0] * world.m[0][i] + side[a][1] * world.m[1][i] + side[a][2] * world.m[2][i]) * s.extent[i];
                    }
                    const float middle = shadow::Map::along(side[a], at);
                    broadFrom_[a] = std::min(broadFrom_[a], middle - w), broadTo_[a] = std::max(broadTo_[a], middle + w);
                }
    }

    // From the middle of a map, along one of its sides; how far the box goes from there
    const auto reaches = [](const shadow::Map& m, const Thing& t, unsigned a, float& w) {
        const float* const axis = a ? m.up : m.right;
        w = std::fabs(axis[0]) * t.extent[0] + std::fabs(axis[1]) * t.extent[1] + std::fabs(axis[2]) * t.extent[2];
        return shadow::Map::along(axis, t.middle) - m.at[a];
    };
    for (unsigned n = unsigned(finest()); n < kStirred; ++n) {
        shadow::Map& m = *level_[n];
        if (!m.known || !m.stir) continue;
        const float pixel = m.pixel();
        // What can be seen of the map. The first picture of a step looks from halfway: from where the eye was a step ago.
        float least[2]{0, 0}, most[2]{kSide, kSide};
        if (view) {
            least[0] = least[1] = 1e9f, most[0] = most[1] = -1e9f;
            for (unsigned k = 0; k < (view->moves ? 2u : 1u); ++k) {
                const auto (*p)[4] = k ? view->projectionBefore : view->projection;
                Matrix back;
                if (!inverse(k ? view->before : view->view, back)) continue;
                const Matrix there = product(m.drawn, back);
                const float far = 2 * m.reach + 1500, x = 1.05f * far / p[0][0], y = 1.05f * far / p[1][1];
                const float ends[5][3]{{0, 0, 0}, {x, y, -far}, {-x, y, -far}, {x, -y, -far}, {-x, -y, -far}};
                for (const auto& c : ends) {
                    float at[3];
                    apply(there, c, at);
                    for (unsigned a = 0; a < 2; ++a) least[a] = std::min(least[a], at[a] * kSide - 4), most[a] = std::max(most[a], at[a] * kSide + 4);
                }
            }
        }
        shadow::Stirred now[kThings];
        unsigned count = 0;
        u8 which[kThings];
        for (unsigned i = 0; i < things; ++i) {
            const Thing& t = thing[i];
            shadow::Box& box = now[count].box;
            bool in = true, finer = n > unsigned(finest()) && level_[n - 1]->known;
            float size = 0;
            for (unsigned a = 0; a < 2 && in; ++a) {
                float w;
                const float c = reaches(m, t, a, w) / pixel + kSide / 2.f;
                w = w / pixel + 1.5f + kRing, size += w;
                const float low = std::max(c - w, 1.f), high = std::min(c + w, kSide - 2.f);
                in = high > low && high > least[a] && low < most[a];
                box.from[a] = u16(low), box.to[a] = u16(high);
                // Well inside of the finer map: nothing reads this one there
                if (!finer) continue;
                const shadow::Map& m_ = *level_[n - 1];
                const float away = reaches(m_, t, a, w), person = shadow::Map::along(a ? m_.up : m_.right, hd_.person) - m_.at[a];
                finer = (m_.whole || m_.wide || std::fabs(away - person) + w < levelOf(n - 1, hd_.walled).read - 60) && std::fabs(away) + w < .95f * m_.reach;
            }
            if (!in || finer || size < 4 + 2 * kRing) continue;
            now[count].key = t.key, now[count].soft = false;
            which[count++] = u8(i);
        }
        // Most of what is seen reads the finest map: its second picture lies in the GPU's own memory, which takes 1.4 ms
        // off a picture of Outset. There is one, so it is copied anew when another map becomes the finest.
        const bool own = n == unsigned(finest()), other = own && std::exchange(stirOf_, &m) != &m, anew = other || !m.copied;
        m.copied = true;
        // What stands as it stood in the last step is there already: pots, crates and doors cost nothing. Where something
        // went, the picture is made anew, with all that reaches in there. To draw a thing once more changes nothing.
        shadow::Box gone[kThings];
        unsigned leaves = 0;
        bool there[kThings]{}, draw[kThings], edge[kThings];
        for (unsigned k = 0; k < m.stirred && !anew; ++k) {
            unsigned i = 0;
            while (i < count && (there[i] || now[i].key != m.thing[k].key || !(now[i].box == m.thing[k].box))) ++i;
            if (i < count) there[i] = true, now[i].soft = m.thing[k].soft;
            else gone[leaves++] = m.thing[k].box;
        }
        unsigned draws = 0, left = kRingTriangles;
        for (unsigned i = 0; i < count; ++i) {
            draw[i] = !there[i] || std::any_of(gone, gone + leaves, [&](const shadow::Box& b) { return b.meets(now[i].box); });
            edge[i] = draw[i] || !now[i].soft;
            if (edge[i]) {
                const unsigned all = kRings * thing[which[i]].triangles;
                if (all > left) edge[i] = now[i].soft = false; // In the next step, if that has less to do
                else left -= all, now[i].soft = true;
            }
            draws += draw[i] + edge[i];
        }
        if (!draws && !leaves && !anew) continue;
        const u32 none[2]{0, 0}, all[2]{kSide - 1, kSide - 1};
        sunWindow({own ? device::sun().color : device::physical(m.stirPlace), device::sun().depth, kSide, kSide, device::sun().format}, none, all);
        if (leaves || anew) {
            Surface whole = kCopied;
            native::Image& image = stillImage_[n];
            image = *m.shade;
            image.minFilter = image.magFilter = 0;
            image.data = std::int32_t(m.place - reinterpret_cast<u8*>(&image));
            whole.image[0] = &image;
            const std::size_t bytes = 4 * leaves * sizeof(Vertex);
            if (!anew && grouped_.begin && grouped_.capacity - grouped_.used > bytes + 32) {
                auto* const v = reinterpret_cast<Vertex*>(grouped_.begin + grouped_.used);
                grouped_.used += (bytes + 31) & ~std::size_t(31);
                for (unsigned i = 0; i < leaves; ++i)
                    for (unsigned k = 0; k < 4; ++k) {
                        const shadow::Box& b = gone[i];
                        const float x = float(k == 1 || k == 2 ? b.to[0] + 1 : b.from[0]) / kSide, y = float(k >= 2 ? b.to[1] + 1 : b.from[1]) / kSide;
                        v[4 * i + k] = {2 * x - 1, 2 * y - 1, -.5f, x, y, {255, 255, 255, 255}};
                    }
                mistQuad(whole, v, leaves);
            } else {
                mistQuad(whole);
                std::fill_n(draw, count, true);
                for (unsigned i = 0; i < count; ++i) now[i].soft &= edge[i];
            }
        }
        casting_ = true;
        const auto before = count_.draws, triangles = count_.triangles;
        const auto lay = [&](unsigned i) {
            if (!w_->room(4 * (kSurfaceRoom + kGroupRoom))) return !(count_.overflow = true);
            const shadow::Box& b = now[i].box;
            const u32 from[2]{b.from[0], b.from[1]}, to[2]{b.to[0], b.to[1]};
            sunScissor(from, to);
            const auto first = count_.draws;
            back_ = isBroad(*thing[which[i]].mesh->pose);
            mesh(*thing[which[i]].mesh);
            back_ = false;
            if (notes) for (unsigned d = first; d < std::min(count_.draws, kNotes); ++d) notes[d] = thing[which[i]].mesh;
            gHdDynamic[1] += (to[0] - from[0] + 1) * (to[1] - from[1] + 1);
            return true;
        };
        eye(eyeOf(m.drawn));
        bool room = true;
        for (unsigned i = 0; i < count && room; ++i)
            if (draw[i]) room = lay(i), ++gHdDynamic[0];
        // Soft edges, as those of what stands still for good: each thing once more, moved a little to all sides, with a part
        // of the light. In the GPU's shadow pictures such a drawing only takes light from what lies behind it.
        for (unsigned k = 0; k < kRings && room && left < kRingTriangles; ++k) {
            Eye beside = eyeOf(m.drawn);
            for (unsigned a = 0; a < 2; ++a) beside.projection[a][3] += kRound[k][a] * 2 / kSide;
            eye(beside);
            left_ = k < kRings / 2 ? 96 : 184;
            for (unsigned i = 0; i < count && room; ++i)
                if (edge[i]) room = lay(i);
        }
        left_ = 0, casting_ = false;
        std::copy(now, now + count, m.thing);
        m.stirred = count;
        if (!room) m.copied = false;     // Something is missing: all of it once more
        gHdSun[5] += count_.triangles - triangles, gHdSun[6] += count_.draws - before;
    }
}

void Painter::sunlight(const Record& record) {
    sunSource_ = sunPick_ = finest();
    if (hd_.reach <= 0 || !fixed_.sun || !layMaps()) {
        hd_.reach = 0;
        for (auto& m : maps_) m.known = false;
        bake_.map = nullptr;
        return;
    }
    if (first_) {
        ++gHdSun[0];
        const Casters casters(record);
        sync();                      // The other list has none of what follows
        const auto size = w_->size();
        if (!record.lost) keepMaps(record, casters);
        stir(record, casters);
        if (w_->size() != size) {
            toScreen();
            synced(), forget();
        }
    }
    bool any = false;
    for (const auto* m : level_) any |= m->known;
    // Without any gain either, nothing would go through the HD looks, and the rock of the lava caves, whose painted colours
    // are numbers there, would be green until the first map is made.
    if (!any) hd_.reach = 0, hd_.gain = std::max(hd_.gain, 1 / 255.f);
    if (notes) trace.cached = count_.draws;
}

// The finest one, around a person. Everything is in it, and every picture draws its own: the person of the moment between
// two steps would stand beside the shadows of the step.
void Painter::closeSun(const Record& record) {
    const unsigned size = device::silhouettes().width == 512 ? 256 : 128;
    isClose_ = false;
    close_.known = false;
    if (hd_.reach <= 0 || !fixed_.sun || hd_.close <= 0) return;
    shadow::Map& k = close_;
    if (!k.place) {
        k.place = static_cast<u8*>(device::silhouettePlace()); // Reserved tiles start at the physical base
        k.size = size, k.deep = 6000;
        closeImage_ = *fixed_.sun;
        closeImage_.width = closeImage_.height = u16(size);
        closeImage_.widthLog2 = closeImage_.heightLog2 = size == 256 ? 8 : 7;
        closeImage_.dataSize = 4 * size * size;
        closeImage_.data = std::int32_t(k.place - reinterpret_cast<const u8*>(&closeImage_));
        k.shade = &closeImage_;
    }
    k.reach = hd_.close;
    const shadow::Map& fine = *level_[0];
    k.aim(fine.known ? fine.way : hd_.way, hd_.person);
    // What stands still is in the finest map already. Seen on a person, its pixels are as small as those of the screen:
    // they are only copied. Drawing the ground and the walls once more took 2 ms of each picture.
    Matrix part = kUnit;
    bool copied = fine.known;
    for (unsigned a = 0; a < 2; ++a) {
        const float wide = k.reach / fine.reach, start = (k.at[a] - fine.at[a]) / (2 * fine.reach) + .5f - wide / 2;
        part.m[a][a] = wide, part.m[a][3] = start;
        copied &= start > fine.low[a] && start + wide < fine.high[a];
    }
    if (copied) {
        k.deep = fine.deep;
        for (unsigned c = 0; c < 4; ++c) k.drawn.m[2][c] = k.look.m[2][c] = fine.drawn.m[2][c];
        k.look.m[2][3] -= 2 * k.pixel() / (2 * k.deep);
    }
    bool any = false;
    for (auto* e = record.first; e && e->kind != Kind::Brighten && !any; e = e->next) {
        if (e->kind != Kind::Mesh) continue;
        const auto& m = *static_cast<const MeshEntry*>(e);
        any = m.actor && isClose(m);
    }
    if (!any) return;
    Eye light = eyeOf(k.drawn);
    light.before = light.view, light.moves = true;
    std::memcpy(light.projectionBefore, light.projection, sizeof light.projection);
    const u32 last = size - 1, start[2]{0, 0}, end[2]{last, last}, inner[2]{1, 1}, outer[2]{last - 1, last - 1};
    const device::Target place{device::silhouettes().color, device::sun().depth, u16(size), u16(size), device::sun().format};
    sunWindow(place, start, end);
    if (copied) {
        Surface whole = kCopied;
        native::Image& image = stillImage_[kSunLevels - 1];
        image = *fine.shade;
        image.minFilter = image.magFilter = 0;
        image.data = std::int32_t(fine.place - reinterpret_cast<u8*>(&image));
        whole.image[0] = &image, whole.texture[0] = &part;
        mistQuad(whole);
    } else mistQuad(kBright);
    sunScissor(inner, outer);
    closing_ = true;
    // A person throws no shadow on what lies right behind: strands of hair, a nose and the corners of a mouth drew ragged
    // patches on the face, three pixels of the screen for one of the map. Arms, a hat and all that stands there still do.
    Matrix behind = k.drawn;
    behind.m[2][3] += 14.f / (2 * k.deep);
    Eye own = eyeOf(behind);
    own.before = own.view, own.moves = true;
    std::memcpy(own.projectionBefore, own.projection, sizeof own.projection);
    const Eye* now = nullptr;
    casting_ = true;
    for (auto& n : near_) n[0] = -1.1f, n[1] = 1.1f;
    bool small = false;
    for (const Entry* e = record.first; e && e->kind != Kind::Brighten; e = e->next) {
        if (e->kind == Kind::Silhouette) small = static_cast<const SilhouetteEntry*>(e)->number != kSilhouettes;
        if (small || (e->kind != Kind::Mesh && e->kind != Kind::Copies)) continue;
        MeshEntry m = *static_cast<const MeshEntry*>(e);
        if (!solid(m) || (e->kind == Kind::Copies && !m.pose->vegetation)) continue;
        if (copied && (m.pose->still || m.pose->vegetation)) continue;
        if (!w_->room(4 * (kSurfaceRoom + kGroupRoom))) { count_.overflow = true; break; }
        if (idle(m)) continue;
        Pose pose;
        if (m.pose->vegetation) m.pose = &resting(m, pose);
        const auto before = count_.draws;
        const auto* base = reinterpret_cast<const u8*>(m.model);
        const Shape& s = reinterpret_cast<const Shape*>(base + m.model->shapes)[m.shape];
        if (e->kind == Kind::Mesh && s.flags & ShapeSkin) { // Without a box of its own
            const Matrix& joint = m.pose->now[reinterpret_cast<const u16*>(base + m.model->matrixTable)[reinterpret_cast<const Group*>(base + m.model->groups)[s.firstGroup].firstMatrix]];
            const float foot[3]{joint.m[0][3], joint.m[1][3], joint.m[2][3]};
            float there[3];
            apply(light.view, foot, there);
            if (std::fabs(there[0]) > 2 || std::fabs(there[1]) > 2) continue;
        }
        if (const Eye* its = m.pose->still || m.pose->vegetation ? &light : &own; its != now) now = its, eye(*now);
        if (e->kind == Kind::Copies) copies(m);
        else mesh(m);
        if (notes) for (unsigned n = before; n < std::min(count_.draws, kNotes); ++n) notes[n] = e;
    }
    casting_ = closing_ = false;
    cellX_ = -1;
    k.known = true;
    w_->one(reg::PictureFlush, 1);
    target(device::screen());
    w_->one(reg::UnitConfig, 1u << 16, 4);
    last_ = nullptr;
}

// Wholly in that map
bool Painter::isClose(const MeshEntry& e) const {
    if (e.pose->eye) return false;
    const auto* base = reinterpret_cast<const u8*>(e.model);
    const Shape& s = reinterpret_cast<const Shape*>(base + e.model->shapes)[e.shape];
    const Matrix& m = e.pose->now[reinterpret_cast<const u16*>(base + e.model->matrixTable)[reinterpret_cast<const Group*>(base + e.model->groups)[s.firstGroup].firstMatrix]];
    const bool boxed = !(s.flags & ShapeSkin) && s.groupCount == 1 && (s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0);
    if (boxed) {
        // Project the oriented box once. Boxing in world axes first
        // inflated the bounds as a rigid part turned, dropping detail.
        constexpr float zero[3]{};
        const auto grid = shadow::receiver(close_.look, m, s.origin, hd_.person);
        // One texel of snap, normal offset and the bright rim, even at 128.
        const float margin = 0.5f - 5.f / float(close_.size);
        return shadow::bounds(grid, zero, s.extent, margin) == shadow::Coverage::Inside;
    }
    float at[3]{m.m[0][3], m.m[1][3], m.m[2][3]}, there[3];
    apply(close_.look, at, there);
    for (unsigned r = 0; r < 2; ++r)
        if (std::fabs(there[r] - 0.5f) > 0.25f) return false;
    return true;
}

// The maps' windows in the coordinates of a mesh, which start at `origin`.
void Painter::windowsOf(const Matrix& world, const float* origin, SunWindows& w) const {
    w.count = 0;
    const auto add = [&](const shadow::Map& m, SunSource source, float read) {
        if (!m.known) return;
        shadow::MapWindow& to = w.window[w.count];
        const Matrix grid = shadow::receiver(m.look, world, origin, hd_.person);
        for (unsigned a = 0; a < 2; ++a) {
            const float* const r = m.look.m[a];
            const float person = r[0] * hd_.person[0] + r[1] * hd_.person[1] + r[2] * hd_.person[2] + r[3];
            std::copy(grid.m[a], grid.m[a] + 4, to.row[a]);
            const float window = m.whole || m.wide ? 9 : read / (2 * m.reach);
            to.low[a] = std::max(m.low[a] - person, -window), to.high[a] = std::min(m.high[a] - person, window);
        }
        to.on = true;
        w.source[w.count++] = source;
    };
    for (unsigned n = unsigned(finest()); n < kSunLevels; ++n) add(*level_[n], SunSource(n), levelOf(n, hd_.walled).read);
}

const shadow::Map& Painter::mapOf(SunSource source) const { return source == SunSource::Close ? close_ : *level_[unsigned(asUsual(source))]; }

} // namespace render
