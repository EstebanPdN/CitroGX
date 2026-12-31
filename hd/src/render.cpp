#include <iterator>
#include <citrogx/hd.hpp>
#include "render/lamp.hpp"
#include "render/idle_storage.hpp"
#include "render/step_queue.hpp"
#include "render/input_time.hpp"
#include "render/fence_time.hpp"
#include "render/audit.hpp"
#include "render/mist.hpp"
#include "device.hpp"
#include "matrix.hpp"
#include "check_lists.hpp"
#include "painter.hpp"
#include "render/fog_mix.hpp"
#include "program_words.h"
#include "sight.hpp"
#include "veiling.hpp"

#include <3ds.h>
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <new>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern const unsigned char citrogxHdVertexPrograms[];
extern const unsigned int citrogxHdVertexPrograms_size;


namespace render {
unsigned gLoudTriangles, gLoudDraws;
static u16* gWatched[4];
static unsigned gWatchedStep[4];
static bool gWatching;
unsigned gNoteTriangles[2048], gNoteDepths[18]; // How many plants lie how many thousands deep

Current current;                     // No constructor: whatever is made before main() may ask
namespace {

// Three steps are alive at a time: the one the game writes, the one the second core turns into commands, and the
// one before that, whose matrices the second still needs.
// Old uses two complete records and a compact command ring. Keep
// the previous pose alive until the builder has consumed it.
unsigned gStepSlots = 3, gListSlots = 4;
std::size_t gStepCapacity = 1536 * 1024;
std::size_t kListWords = 160 * 1024;
constexpr double kTicksPerMs = 268111.856;

// What a camera was when it was last used.
struct Last {
    Matrix view;
    float place[3], projection[4][4], origin[3];
    unsigned step;
    bool there;
    const Eye* eye;                  // Of that step
    const Pose* world;
};

// Shows nothing: for a camera that found no room any more.
constexpr Eye kLostEye{kUnit, kUnit, {{0, 0, 0, 2}, {0, 0, 0, 2}, {0, 0, 0, 0}, {0, 0, 0, 1}}, {}, false, true};

void* gStepMemory;
u32* gListMemory;
std::atomic<u32*> gAuditMemory{};
Record gRecords[3];
Last gLast[unsigned(Slot::Count)];
unsigned& gStep = current.step;     // The step the game draws; those before it are handed over
unsigned gPictures;                  // Pictures of all steps begun
bool gInStep;
const Surface* gKept;                // The last surface keepSurface() kept in this step
float (&gOrigin)[3] = current.origin; // Where the vertices of world() count from
float (&gEyePlace)[3] = current.eyePlace;
Pose gUnitWorld{&kUnit, nullptr, nullptr, 1, false, false, 0, 0}; // The painter writes in it
const Pose*& gWorld = current.world; // Null before the first step
unsigned gCopies;                    // Of the picture, in this step
std::uint8_t* gQuads;                // Where the step's next quads go, and how many bytes are left there
std::size_t gQuadsLeft;
BatchEntry* gQuadEntry;              // The draw that the last quads belong to
std::uint16_t* gShared;              // The same for the indices of shared()
std::size_t gSharedLeft;
std::uint32_t gSharedFirst;          // Vertices that the draw has already
constexpr std::size_t kSharedRoom = 8 * kMostPattern;
const Eye* gEye;                     // Of the last camera() or flat(); null: unknown

Sight gSight;                        // For vertices of world()
const Eye* gSightEye;                // Whose it is
constexpr std::size_t kQuadRoom = 4 * kMostQuads * kMostStride;
alignas(8) std::uint8_t gNowhere[kQuadRoom]; // Quads there was no room for

Fixed gFixed;
void* gFixedMemory;
Thread gThread;
LightSemaphore gHanded;
std::atomic<bool> gBuilding{};
LightEvent gBuiltEvent;
std::atomic<unsigned> gBuilt;            // Steps whose commands are written
std::atomic<bool> gStop;
Count gCount;                        // Builder only, including drawSlowly()
VideoMemory* gVideo;                 // The painter's
bool gDirectMist;

// The last step handed over and the last picture built can be different.
// Share only their counters. Never hold this lock while drawing or waiting.
LightLock gStatsLock = 1;
struct StepStats {
    unsigned recordBytes, vertexBytes, lost;
} gStepStats;
struct BuildStats {
    unsigned draws, triangles, culled, words, crooked, lost;
    VideoMemory::Numbers video;
} gBuildStats;

void publishStep(const Record& r) {
    const unsigned bytes = unsigned(r.recordSize()), vertices = unsigned(r.vertexSize());
    LightLock_Lock(&gStatsLock);
    gStepStats = {bytes, vertices, gStepStats.lost + r.lost};
    LightLock_Unlock(&gStatsLock);
}

void publishBuild(bool overflow) {
    const auto video = gVideo->numbers();
    const unsigned crooked = crookedImages();
    LightLock_Lock(&gStatsLock);
    gBuildStats = {gCount.draws, gCount.triangles, gCount.culled, gCount.words, crooked, gBuildStats.lost + overflow, video};
    LightLock_Unlock(&gStatsLock);
}

// Keep division out of the inner draw path on ARM11.
inline unsigned stepSlot(unsigned n) { return gStepSlots == 2 ? n & 1u : n % 3u; }
Record& record() { return gRecords[stepSlot(gStep)]; }

unsigned gHold = 1;                  // Refreshes that the next step's pictures stay

// The images and indices every picture uses.
bool makeFixed(bool isNew) {
    constexpr std::size_t kRamp = 256 * 8 * 2, kWhite = 8 * 8 * 2, kIndices = kQuads * 6 * 2;
    constexpr std::size_t kHeads = 1280, kLampSide = 32, kLampBytes = kLampSide * kLampSide * 2;
    constexpr std::size_t kHues = 16, kHueBytes = 256 * kHues * 4;
    constexpr std::size_t kRims = 32, kRimBytes = 256 * kRims * 2;
    const unsigned hues = isNew ? std::size(gFixed.hue) : 1; // The others are the HD mode's
    const auto size = kHeads + 2 * kRamp + kLampBytes + hues * kHueBytes + (isNew ? kRimBytes : 0) + 2 * kWhite + kIndices + 4 * sizeof(Vertex);
    auto* memory = static_cast<u8*>(gFixedMemory = device::linear(size, 128));
    if (!memory) return false;
    std::memset(memory, 0, kHeads);
    constexpr unsigned black = 8 + 2 * device::kCopies + device::kGlows;
    static_assert((black + 2 + std::size(decltype(gFixed.hue){})) * sizeof(native::Image) <= kHeads && !(kHeads % native::kGpuAlign));
    auto* images = reinterpret_cast<native::Image*>(memory);
    u8* pixels = memory + kHeads;
    const auto image = [&](native::Image& t, unsigned width, unsigned widthLog2) {
        t.format = native::PixelFormat::LA8;
        t.alpha = 2;
        t.width = u16(width), t.height = 8;
        t.widthLog2 = u8(widthLog2), t.heightLog2 = 3;
        t.minFilter = t.magFilter = 1;
        t.levels = 1;
        t.dataSize = width * 16;
        t.data = std::int32_t(pixels - reinterpret_cast<u8*>(&t));
    };
    image(images[0], 256, 8);
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 256; ++x) {
            u8* p = pixels + native::texelIndex(x, y, 256) * 2;
            p[0] = u8(x), p[1] = 255; // Alpha, then grey
        }
    pixels += kRamp;
    native::Image& slow = images[6 + 2 * device::kCopies + device::kGlows];
    image(slow, 256, 8);
    static_assert(fogmix::kRows == 8 && std::size(decltype(gFixed.hue){}) == 1 + fogmix::kRows);
    const auto fogShare = [](unsigned x, unsigned row) {
        const float f = float(x) / 255;
        return u8(fogmix::share(f * f, fogmix::brightnessOf(float(row))) * 255 + 0.5f);
    };
    for (unsigned y = 0; y < 8; ++y)
        for (unsigned x = 0; x < 256; ++x) {
            u8* p = pixels + native::texelIndex(x, y, 256) * 2;
            p[0] = fogShare(x, 7 - y), p[1] = 255; // The first row of an image is its upper one
        }
    pixels += kRamp;
    // How a lamp's light falls off to both sides of the middle. It is taken twice, for right and up and for the depth,
    // and the product of the two is nearly the same in all directions.
    native::Image& lamp = images[7 + 2 * device::kCopies + device::kGlows];
    image(lamp, kLampSide, 5);
    lamp.height = kLampSide, lamp.heightLog2 = 5, lamp.dataSize = kLampBytes;
    for (unsigned y = 0; y < kLampSide; ++y)
        for (unsigned x = 0; x < kLampSide; ++x) {
            const auto along = [](unsigned n) {
                // Clamp sampling extends the end texels indefinitely.
                // Rounding the last 0.60/255 up to one lit a long thin
                // strip far outside the radius of each torch.
                if (n==0 || n+1==kLampSide) return 0.f;
                return lampLeft((float(n) + 0.5f) / (kLampSide / 2.f) - 1);
            };
            u8* p = pixels + native::texelIndex(x, y, kLampSide) * 2;
            p[0] = u8(along(x) * along(y) * 255 + 0.5f), p[1] = 255;
        }
    pixels += kLampBytes;
    // Upwards half of a hue: a green of 1, and blue beside red from an eighth in steps of a quarter.
    for (unsigned n = 0; n < hues; ++n) {
        u8 alpha[256];
        for (unsigned x = 0; x < 256; ++x) alpha[x] = n ? fogShare(x, n - 1) : u8(x);
        native::Image& hue = images[black + 1 + n];
        image(hue, 256, 8);
        hue.format = native::PixelFormat::RGBA8;
        hue.height = kHues, hue.heightLog2 = 4, hue.dataSize = kHueBytes;
        for (unsigned y = 0; y < kHues; ++y) {
            const float root = std::sqrt((float(kHues - 1 - y) + 0.5f) * 4 / kHues);
            for (unsigned x = 0; x < 256; ++x) {
                u8* p = pixels + native::texelIndex(x, y, 256) * 4;
                p[0] = alpha[x];
                p[1] = u8(std::min(root / 2, 1.f) * 255 + 0.5f), p[2] = 128, p[3] = u8(std::min(0.5f / root, 1.f) * 255 + 0.5f);
            }
        }
        gFixed.hue[n] = &hue;
        pixels += kHueBytes;
    }
    // The game's own ramp, `toon`, is the same in all of its rows. What the Wii U adds where a surface turns away from the
    // eye lies across it, without another image or stage: light by the power of five, as a colour.
    if (isNew) {
        native::Image& rim = images[black + 1 + std::size(gFixed.hue)];
        image(rim, 256, 8);
        rim.format = native::PixelFormat::HILO8, rim.alpha = 0;
        rim.height = kRims, rim.heightLog2 = 5, rim.dataSize = kRimBytes;
        for (unsigned y = 0; y < kRims; ++y)
            for (unsigned x = 0; x < 256; ++x) {
                static constexpr u8 rise[]{0, 1, 1, 2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 13, 14, 14, 15}; // Of 15, from texel 118 on
                u8* p = pixels + native::texelIndex(x, y, 256) * 2;
                const float t = (float(kRims - 1 - y) + 0.5f) / kRims;
                p[0] = u8(t * t * t * t * 255 + 0.5f), p[1] = x < 118 ? 0 : x - 118 < std::size(rise) ? rise[x - 118] * 17 : 255; // Green, then red
            }
        gFixed.rim = &rim;
        pixels += kRimBytes;
    }
    image(images[1], 8, 3);
    std::memset(pixels, 255, kWhite);
    pixels += kWhite;
    image(images[black], 8, 3);
    std::memset(pixels, 0, kWhite);
    pixels += kWhite;
    gFixed.black = &images[black];
    auto* quads = reinterpret_cast<u16*>(pixels);
    for (unsigned q = 0; q < kQuads; ++q) {
        static constexpr u8 corner[6]{0, 1, 2, 0, 2, 3};
        for (unsigned i = 0; i < 6; ++i) quads[6 * q + i] = u16(4 * q + corner[i]);
    }
    auto* quad = reinterpret_cast<Vertex*>(pixels + kIndices);
    for (unsigned i = 0; i < 4; ++i) {
        const float u = i == 1 || i == 2 ? 1.f : 0.f, v = i >= 2 ? 1.f : 0.f;
        quad[i] = {2*u-1, 2*v-1, -0.5f, u, v, {255, 255, 255, 255}};
    }
    gFixed.screenQuad = quad;
    device::flush(memory, size);
    gFixed.fogRamp = &images[0], gFixed.slowRamp = &slow, gFixed.lamp = &lamp;
    gFixed.white = &images[1];
    gFixed.quads = quads;

    for (unsigned i = 0; i < device::kCopies; ++i) {
        native::Image& t = images[2 + i];
        const bool half = Copy(i) == Copy::Soft, depth = Copy(i) == Copy::Depth;
        t.format = native::PixelFormat::RGBA8;
        t.widthLog2 = half ? 7 : 8, t.heightLog2 = half ? 8 : 9;
        t.width = u16(1u << t.widthLog2), t.height = u16(1u << t.heightLog2);
        t.minFilter = t.magFilter = !depth;
        t.levels = 1;
        t.data = std::int32_t(static_cast<u8*>(device::copyPlace(i)) - reinterpret_cast<u8*>(&t));
        gFixed.copies[i] = &t;
    }
    native::Image& small = images[2 + device::kCopies];
    small.format = native::PixelFormat::RGBA4;
    small.alpha = 2;
    small.width = device::silhouettes().width, small.height = 512;
    small.widthLog2 = small.width == 512 ? 9 : 8, small.heightLog2 = 9;
    small.minFilter = small.magFilter = 1;
    small.levels = 1;
    small.data = std::int32_t(static_cast<u8*>(device::silhouettePlace()) - reinterpret_cast<u8*>(&small));
    gFixed.silhouettes = &small;
    gFixed.mist = nullptr;
    if (device::mistPlace()) {
        native::Image& mist = images[3 + device::kCopies];
        mist.format = native::PixelFormat::RGBA8;
        mist.alpha = 2;
        mist.widthLog2 = device::kMistX, mist.heightLog2 = device::kMistY;
        mist.width = device::mist().width, mist.height = device::mist().height;
        mist.minFilter = mist.magFilter = mist.levels = 1;
        mist.data = std::int32_t(static_cast<u8*>(device::mistPlace()) - reinterpret_cast<u8*>(&mist));
        gFixed.mist = &mist;
    }
    for (unsigned i = 0; i < device::kCopies; ++i) {
        native::Image& t = images[4 + device::kCopies + i];
        t.format = native::PixelFormat::RGBA8;
        t.alpha = 2;
        t.widthLog2 = 8, t.heightLog2 = 9;
        t.width = 256, t.height = 512;
        t.minFilter = t.magFilter = Copy(i) == Copy::Soft; // Between four pixels, or in the middle of one
        t.levels = 1;
        t.data = std::int32_t(static_cast<u8*>(device::picturePlace(Copy(i) == Copy::Depth)) - reinterpret_cast<u8*>(&t));
        gFixed.picture[i] = &t;
    }

    // The picture once more, to be read between its pixels for the glow of the HD mode.
    native::Image& wide = images[4 + 2 * device::kCopies];
    wide = images[4 + device::kCopies];
    wide.minFilter = wide.magFilter = 1;
    wide.data = std::int32_t(static_cast<u8*>(device::picturePlace(false)) - reinterpret_cast<u8*>(&wide));
    gFixed.wide = &wide;
    for (unsigned i = 0; i < device::kGlows; ++i) {
        gFixed.glow[i] = nullptr;
        if (!device::glowPlace(i)) continue;
        native::Image& t = images[5 + 2 * device::kCopies + i];
        t.format = native::PixelFormat::RGBA8;
        t.alpha = 2;
        t.widthLog2 = i == 0 || i == 3 ? 7 : 6, t.heightLog2 = u8(t.widthLog2 + 1);
        t.width = u16(1u << t.widthLog2), t.height = u16(1u << t.heightLog2);
        t.minFilter = t.magFilter = t.levels = 1;
        t.data = std::int32_t(static_cast<u8*>(device::glowPlace(i)) - reinterpret_cast<u8*>(&t));
        gFixed.glow[i] = &t;
    }

    gFixed.sun = nullptr;
    if (device::sunPlace()) {
        native::Image& t = images[5 + 2 * device::kCopies + device::kGlows];
        t.format = native::PixelFormat::RGBA8;
        t.widthLog2 = t.heightLog2 = 9;
        t.width = t.height = u16(device::kSunSize);
        t.minFilter = t.magFilter = t.levels = 1;
        t.data = std::int32_t(static_cast<u8*>(device::sunPlace()) - reinterpret_cast<u8*>(&t));
        gFixed.sun = &t;
    }

    // The words of the first program load the code of both.
    constexpr unsigned kRoom = 2048;
    std::vector<u32> spare(kRoom);
    if (gFixed.sun) {
        for (unsigned kind = 0; kind < 2; ++kind) {
            auto& words = gFixed.hdProgram[kind];
            words.resize(kRoom);
            u32 entry{};
            const unsigned n = citrogxHdProgramWords(citrogxHdVertexPrograms, citrogxHdVertexPrograms_size, 0, kind + 1, words.data(), kRoom, &entry);
            words.resize(n);
            if (!n) return false;
        }
    }
    gFixed.program.resize(kRoom);
    const unsigned words = citrogxHdProgramWords(citrogxHdVertexPrograms, citrogxHdVertexPrograms_size, 0, 0, gFixed.program.data(), kRoom, &gFixed.entry[0]);
    gFixed.program.resize(words);
    return words && citrogxHdProgramWords(citrogxHdVertexPrograms, citrogxHdVertexPrograms_size, 1, 0, spare.data(), kRoom, &gFixed.entry[1]);
}

void (*gCostLine)(const char*);
std::atomic<unsigned> gCostPictures;
const Entry** gNotes;

// The name of the material that a shape of a model has.
const char* materialOf(const native::Model& m, unsigned shape) {
    const auto* base = reinterpret_cast<const u8*>(&m);
    const auto swapped = [&](std::size_t i) { const u16 v = reinterpret_cast<const u16*>(base + m.hierarchy)[i]; return u16(v << 8 | v >> 8); };
    unsigned material = 0;
    for (std::size_t i = 0;; i += 2) {
        const u16 type = swapped(i), value = swapped(i + 1);
        if (type == 0) return "?";
        if (type == 0x11) material = value;
        if (type == 0x12 && value == shape) break;
    }
    const u8* names = base + m.materialNames; // The game's table: big-endian pairs of a key and a place
    const u8* pair = names + 4 + 4 * material;
    return material < m.materialCount ? reinterpret_cast<const char*>(names + (pair[2] << 8 | pair[3])) : "?";
}

void drawSlowly(unsigned picture, const PainterTrace& until) {
    auto* cost = static_cast<float*>(std::calloc(Painter::kNotes, sizeof(float)));
    char line[280];
    if (!cost || !gNotes || !device::submitSlowly(picture, gVideo->loads(), gVideo->loadCount(), gCount.part, gCount.parts, cost, Painter::kNotes)) gCostLine("costs: not enough memory\n");
    float all = 0;
    const unsigned draws = std::min(gCount.draws, Painter::kNotes);
    for (unsigned d = 0; cost && gNotes && d < draws; ++d) {
        const Entry* e = gNotes[d];
        all += cost[d];
        if (d<until.clear || !e) {
            const char* phase = d < until.cached ? "static" : d < until.nearMap ? "dynamic" :
                                d < until.closeMap ? "close" : d < until.clear ? "clear" : "other";
            if (e && (e->kind==Kind::Mesh || e->kind==Kind::Copies)) {
                const auto& m=*static_cast<const MeshEntry*>(e);
                const auto* base=reinterpret_cast<const u8*>(m.model);
                const unsigned shape=e->kind==Kind::Mesh ? m.shape : 0;
                const auto& s=reinterpret_cast<const native::Shape*>(base+m.model->shapes)[shape];
                std::snprintf(line,sizeof line,
                    "cost %u %u %.1f setup %s %s %p %u tris %u flags %u actor %u fixed %u copies %u\n",
                    picture,d,cost[d],phase,materialOf(*m.model,shape),static_cast<const void*>(m.model),
                    shape,unsigned(s.indexCount/3),unsigned(s.flags),unsigned(m.actor),unsigned(m.pose->still),
                    unsigned(e->kind==Kind::Copies));
            } else std::snprintf(line, sizeof line, "cost %u %u %.1f setup %s\n", picture, d, cost[d], phase);
        } else if (e->kind == Kind::Mesh || e->kind == Kind::Copies) {
            const auto& m = *static_cast<const MeshEntry*>(e);
            const u8* base = reinterpret_cast<const u8*>(m.model);
            const native::Shape& s = reinterpret_cast<const native::Shape*>(base + m.model->shapes)[m.shape];
            const auto* group = reinterpret_cast<const native::Group*>(base + m.model->groups) + s.firstGroup;
            const Matrix& w = m.pose->now[reinterpret_cast<const u16*>(base + m.model->matrixTable)[group->firstMatrix]];
            const bool skin = s.flags & native::ShapeSkin;
            float at[3];
            for (unsigned r = 0; r < 3; ++r) at[r] = w.m[r][3] + (skin ? 0 : w.m[r][0] * s.origin[0] + w.m[r][1] * s.origin[1] + w.m[r][2] * s.origin[2]);
            std::snprintf(line, sizeof line, "cost %u %u %.1f mesh %s %p %u tris %u actor %u still %u skin %u groups %u eye %u at %.0f %.0f %.0f size %.0f %.0f %.0f\n", picture, d, cost[d], materialOf(*m.model, m.shape), static_cast<const void*>(m.model), m.shape,
                          gNoteTriangles[d], unsigned(m.actor), unsigned(m.pose->still), skin, unsigned(s.groupCount), unsigned(m.pose->eye), double(at[0]), double(at[1]), double(at[2]), double(s.extent[0]), double(s.extent[1]), double(s.extent[2]));
        } else if (e->kind == Kind::Batch || e->kind == Kind::Mist) {
            const auto& b = *static_cast<const BatchEntry*>(e);
            std::snprintf(line, sizeof line, "cost %u %u %.1f batch %p %p %lu marks %u sun %u\n", picture, d, cost[d], static_cast<const void*>(b.surface->look), static_cast<const void*>(b.surface->image[0]), static_cast<unsigned long>(gNoteTriangles[d] * 3), unsigned(b.surface->marks), unsigned(b.surface->sunlit));
        } else std::snprintf(line, sizeof line, "cost %u %u %.1f kind %u\n", picture, d, cost[d], unsigned(e->kind));
        gCostLine(line);
    }
    for (unsigned i = 0; i < 18; ++i) {
        std::snprintf(line, sizeof line, "plants %u %u\n", i, gNoteDepths[i]);
        gCostLine(line), gNoteDepths[i] = 0;
    }
    std::snprintf(line, sizeof line, "costs of picture %u: %u drawings, %.2f ms\n", picture, draws, all / 1000);
    gCostLine(line);
    std::free(cost);
}

void audit(Count& count) {
    u32* const memory = gAuditMemory.load();
    if (!memory) return;
    for (unsigned i = 0; i < count.parts; ++i) {
        auto& p = count.part[i];
        u32* copy = memory + (p.words - gListMemory);
        std::memcpy(copy, p.words, p.count * 4);
        p.audit = copy;
    }
}

#ifdef CITROGX_HD_CHECK_PAIRS
// Every 16th step: both lists once more and each on its own, with nothing left out, must ask for the same. And what a list
// on its own shows must be in those that went to the GPU.
template <class Painter> void checkPairs(Painter& painter, const Record& r, const Words (&given)[2]) {
    static u32* spare;
    static unsigned steps, lines, room;
    if (room != kListWords) {        // Another profile has lists of another size
        if (spare) device::releaseLinear(spare);
        spare = static_cast<u32*>(device::linear(3 * kListWords * 4, 128));
        room = spare ? kListWords : 0;
    }
    if (!spare || steps++ % 16 || lines >= 400) return;
    Words w[3];
    const auto clean = [&](unsigned i) { w[i] = Words(spare + i * kListWords, spare + (i + 1) * kListWords); };
    char where[2][160]{}, line[512];
    unsigned missing[2];
    for (unsigned k = 0; k < 2; ++k) {
        clean(2);
        painter.check = Painter::Check::Again;
        painter.paint(r, !k, !k, w[2]);
        missing[k] = missingDrawings(w[2].data(), w[2].size(), given[k].data(), given[k].size());
    }
    Count counts[2];
    clean(0), clean(1);
    painter.check = Painter::Check::Everything;
    painter.paintBoth(r, w[0], w[1], counts);
    ListsDiffer d[2];
    for (unsigned k = 0; k < 2; ++k) {
        clean(2);
        painter.paint(r, !k, !k, w[2]);
        d[k] = compareLists(w[k].data(), w[k].size(), w[2].data(), w[2].size(), where[k], sizeof where[k]);
    }
    painter.check = Painter::Check::None;
    publishBuild(false); // Include crooked images from the diagnostic passes.
    std::snprintf(line, sizeof line, "pair of picture %u: %u and %u drawings, %u and %u differences, %u and %u missing, %u and %u stretched %s | %s\n", r.firstPicture,
                  d[0].drawings, d[1].drawings, d[0].different, d[1].different, missing[0], missing[1], d[0].stretched, d[1].stretched, where[0], where[1]);
    std::fputs(line, stdout);
    ++lines;
}
#else
template <class Painter> void checkPairs(Painter&, const Record&, const Words (&)[2]) {}
#endif

// The two pictures of a step from one walk over what it drew.
template <class Painter> void buildBoth(Painter& painter, const Record& r, unsigned offset) {
    const unsigned first = r.firstPicture + offset;
    if (first + 1 >= gListSlots) device::waitList(first + 1 - gListSlots, device::Waiter::Builder);
    if (device::stalled()) return;
    gBuilding.store(true, std::memory_order_relaxed);
    Words words[2];
    for (unsigned part = 0; part < 2; ++part) {
        u32* const memory = gListMemory + ((first + part) & (gListSlots - 1)) * kListWords;
        words[part] = Words(memory, memory + kListWords);
    }
    const u64 start = svcGetSystemTick();
    static Count counts[2];
    painter.paintBoth(r, words[0], words[1], counts, offset);
    const float buildMs = float(double(svcGetSystemTick() - start) / kTicksPerMs) / 2; // Of each
    gBuilding.store(false, std::memory_order_relaxed);
    gCount = counts[1];
    publishBuild(counts[0].overflow);
    // What is brought into the GPU's own memory comes before the first of the two.
    for (unsigned part = 0; part < 2; ++part) {
        audit(counts[part]);
        device::flush(words[part].data(), words[part].size() * 4);
        const bool last = offset + part + 1 == r.pictures;
        device::submit(first + part, gVideo->loads(), part ? 0 : gVideo->loadCount(), counts[part].part, counts[part].parts, r.firstQuestion, last ? r.questions : 0, buildMs);
    }
    if (r.pictures == 2) checkPairs(painter, r, words);
}

alignas(Painter) alignas(OldPainter) std::byte gPainterMemory[std::max(sizeof(Painter), sizeof(OldPainter))]; // Only one of them is made

// `Painter`: the New 3DS's, with the HD mode, or the Old's.
template <class Painter> void work(void*) {
    // Not on this thread's stack: with its lists and maps it is as large as the whole stack, and what paints lies on top.
    static_assert(sizeof(Painter) <= sizeof gPainterMemory);
    Painter& painter = *new (gPainterMemory) Painter(gFixed);
    gVideo = &painter.video();
    gVideo->start();
    publishBuild(false);
    for (unsigned n = 0;; ++n) {
        LightSemaphore_Acquire(&gHanded, 1);
        if (gStop) {
            if constexpr (Painter::kHd) painter.releaseMaps();
            if (!device::stalled()) {
                gVideo->stop();
                painter.~Painter();
            }
            gVideo = nullptr;
            return;
        }
        const Record& r = gRecords[stepSlot(n)];
        device::flush(r.vertexStart(), r.vertexSize());
        const bool pairs = r.pictures >= 4 || (r.pictures == 2 && !gCostPictures);
        if (pairs) for (unsigned base=0; base<r.pictures && !device::stalled(); base+=2)
            buildBoth(painter, r, base);
        for (unsigned part = pairs ? r.pictures : 0; part < r.pictures; ++part) {
            const unsigned picture = r.firstPicture + part;
            if (picture >= gListSlots) device::waitList(picture - gListSlots, device::Waiter::Builder); // Its command memory is free again
            // A timeout releases the waiter, never the GPU's slot. Acknowledge
            // the step below so finish() can still join the builder.
            if (device::stalled()) break;
            gBuilding.store(true,std::memory_order_relaxed);
            u32* memory = gListMemory + (picture & (gListSlots - 1)) * kListWords;
            Words words(memory, memory + kListWords);
            const u64 start = svcGetSystemTick();
            const bool slowly = gCostPictures;
            if (slowly) painter.notes = gNotes = static_cast<const Entry**>(std::calloc(Painter::kNotes, sizeof(Entry*)));
            gCount = painter.paint(r, part + 1 < r.pictures, !part, words);
            audit(gCount);
            device::flush(words.data(), words.size() * 4);
            const float buildMs = float(double(svcGetSystemTick() - start) / kTicksPerMs);
            gBuilding.store(false,std::memory_order_relaxed);
            publishBuild(gCount.overflow);
            const bool last = part + 1 == r.pictures;
            if (slowly) {
                drawSlowly(picture, painter.trace);
                painter.notes = nullptr;
                std::free(gNotes);
                --gCostPictures;
            } else device::submit(picture, gVideo->loads(), gVideo->loadCount(), gCount.part, gCount.parts, r.firstQuestion, last ? r.questions : 0, buildMs);
        }
        gBuilt = n + 1;
        LightEvent_Signal(&gBuiltEvent);
    }
}

void waitBuilt(unsigned steps) {
    while (int(gBuilt - steps) < 0) LightEvent_Wait(&gBuiltEvent);
}

// The camera jumped: nothing lies between its two places.
bool jumped(const Last& last, const Matrix& view, const float* eye) {
    float turn = 0, way = 0;
    for (int r = 0; r < 3; ++r) {
        for (int c = 0; c < 3; ++c) turn += last.view.m[r][c] * view.m[r][c];
        const float d = eye[r] - last.place[r];
        way += d * d;
    }
    return (turn - 1) / 2 < 0.82f || way > 800.f * 800.f; // 35 degrees
}

} // namespace

bool buildingCommands() { return gBuilding.load(std::memory_order_relaxed); }
void costs(void (*line)(const char*), unsigned pictures) { gCostLine = line, gCostPictures = line ? pictures : 0; }
void keepLists(void (*sink)(unsigned, unsigned, const std::uint32_t*, std::size_t), unsigned pictures) { device::keepLists(sink, pictures); }

// Nothing more goes into the memory of a step that was handed over, or of a session that ended.
static void closeRecord() {
    gKept = nullptr;
    gQuads = nullptr;
    gQuadsLeft = 0;
    gQuadEntry = nullptr;
    gShared = nullptr;
    gSharedLeft = 0;
}
static void forgetEye() {
    gEye = gSightEye = nullptr;
    gOrigin[0] = gOrigin[1] = gOrigin[2] = 0;
    gWorld = &gUnitWorld;
}

static void releaseSession() {
    closeRecord();
    forgetEye();
    gInStep = false;
    device::stop();
    if (device::stalled()) return;
    device::releaseLinear(gFixedMemory);
    device::releaseLinear(gListMemory);
    if (u32* audit = gAuditMemory.exchange(nullptr)) device::releaseLinear(audit);
    device::releaseLinear(gStepMemory);
    gFixedMemory = gStepMemory = nullptr;
    gListMemory = nullptr;
    gFixed = {};
    for (auto& p : gWatched) {
        device::releaseLinear(p);
        p = nullptr;
    }
    gWatching = false;
    gCostPictures = 0;
    gHold = 1;
    forgetVeils();
}

bool start(void (*report)(const char*)) {
    return start(Profile::Automatic, report);
}

bool start(Profile profile, void (*report)(const char*)) {
    if (gThread || device::stalled()) return false;
    bool isNew = false;
    APT_CheckNew3DS(&isNew);
    const bool newCore = isNew;
    isNew = isNew && profile == Profile::Automatic;
    if (!device::start(report, isNew)) return false;
    gStepSlots = isNew ? 3 : 2;
    // Keep a second pair available while the GPU finishes the first pair.
    gListSlots = 4;
    kListWords = (isNew ? 160u : 112u) * 1024;
    gStepCapacity = (isNew ? 1536u : 1408u) * 1024;
    gStepMemory = device::linear(gStepSlots * gStepCapacity, 128);
    gListMemory = static_cast<u32*>(device::linear(gListSlots * kListWords * 4, 128));
    if (!gListMemory && !isNew) {
        gListSlots = 2;
        kListWords = 160 * 1024;
        gListMemory = static_cast<u32*>(device::linear(gListSlots*kListWords*4,128));
    }
    if (!gStepMemory || !gListMemory || !makeFixed(isNew)) {
        releaseSession();
        return false;
    }
    gBuildStats = {};
    gStepStats = {};
    for (unsigned i = 0; i < gStepSlots; ++i) gRecords[i].place(static_cast<u8*>(gStepMemory) + i * gStepCapacity, gStepCapacity);
    for (Last& l : gLast) l = {};
    gStep = gPictures = 0;
    publishStep(record());
    gWorld = &gUnitWorld;
    gBuilt = 0;
    gStop = false;
    gInStep = false;
    LightSemaphore_Init(&gHanded, 0, gStepSlots + 1);
    LightEvent_Init(&gBuiltEvent, RESET_ONESHOT);
    const ThreadFunc builder = isNew ? work<Painter> : work<OldPainter>;
    gThread = threadCreate(builder, nullptr, 32 * 1024, 0x19, newCore ? 2 : 1, false);
    if (!gThread && report) report("Renderer: dedicated worker unavailable, sharing the game core");
    if (!gThread) gThread = threadCreate(builder, nullptr, 32 * 1024, 0x19, -2, false);
    if (!gThread) releaseSession();
    return gThread != nullptr;
}

bool auditLists() {
    if (!gAuditMemory.load()) gAuditMemory = static_cast<u32*>(device::linear(gListSlots * kListWords * 4, 128));
    return gAuditMemory.load() != nullptr;
}

void stop() {
    if (!gThread) return;
    finish();
    gStop = true;
    LightSemaphore_Release(&gHanded, 1);
    threadJoin(gThread, U64_MAX);
    threadFree(gThread);
    gThread = nullptr;
    releaseSession();
}

StepQueue stepQueue() {
    if (!gThread) return {};
    const unsigned done=device::listsDone();
    const unsigned need=gStepSlots==2 ? gStep : gStep-1;
    const bool builder=gStep>=2 && int(gBuilt.load(std::memory_order_acquire)-need)<0;
    const auto& r=record();
    const bool gpu=gStep>=gStepSlots && int(done-(r.firstPicture+r.pictures))<0;
    return {gPictures-done,builder || gpu};
}

void beginStep(unsigned pictures) {
    if (!gThread || gInStep || device::stalled()) return;
    if (pictures != 1 && pictures != 2 && pictures != 4) return;
    if (pictures == 4 && gListSlots < 4) pictures = 2;
    Record& r = record();
    if (gStep >= 2) waitBuilt(gStepSlots == 2 ? gStep : gStep - 1);                       // The step before last has read its predecessor
    if (gStep >= gStepSlots) device::waitList(r.firstPicture + r.pictures - 1, device::Waiter::Game); // The GPU has read this memory's vertices
    if (device::stalled()) return;
    r.empty();
    r.firstPicture = gPictures;
    r.pictures = pictures;
    device::hold(gPictures, pictures, gHold);
    gPictures += pictures;
    closeRecord();
    forgetEye();
    gCopies = 0;
    gInStep = true;
}

unsigned gPairPressure[7]{};
bool confirmIntermediatePair() {
    auto& r = record();
    const auto& scene = gLast[unsigned(Slot::Scene)];
    if (!gInStep || r.pictures < 4) return false;
    // Never fill a backlog with more work. The additional poses
    // have to fit both the command builder and the hardware queue: the
    // two pictures of a pair still under way and one ready for the LCD.
    const auto timing=device::times();
    const bool healthy=timing.sustains;
    const unsigned depth=r.firstPicture-timing.following;
    const unsigned allowed=3;
    ++gPairPressure[healthy ? std::min(depth,5u) : 6u];
    const bool spare=healthy && depth<=allowed;
    if (spare && gListSlots == 4 && !gCostPictures && !r.hd.reach && !r.hd.gain &&
        !r.lost && scene.there && scene.step == gStep && scene.eye && scene.eye->moves) return true;
    gPictures -= r.pictures - 2;
    r.pictures = 2;
    return false;
}

void endStep() {
    if (!gInStep) return;
    if (gWatching) readPicture(gWatched[gStep & 3]), gWatchedStep[gStep & 3] = gStep;
    gInStep = false;
    closeRecord();
    device::associateControls(record().firstPicture,record().pictures);
    publishStep(record());
    ++gStep;
    LightSemaphore_Release(&gHanded, 1);
}

bool prepareSuspend() {
    if (!gThread) return true;
    const auto start=svcGetSystemTick();
    // Do not wait on a VBlank or a command event that can be suspended.
    do {
        if (int(gBuilt.load(std::memory_order_acquire)-gStep)>=0 && device::transfersIdle()) return true;
        if (device::stalled()) break;
        svcSleepThread(300'000);
    } while (svcGetSystemTick()-start < SYSCLOCK_ARM11/4);
    return false;
}

void* idleCommands(std::size_t& bytes) {
    bytes=0;
    // The builder may still be using the last record after the game has
    // handed it over. Its completion plus the final transfer must precede
    // any CPU writes into the command ring. Never borrow an active list.
    if (!gThread || !gListMemory || gInStep || device::stalled() || !prepareSuspend()) return nullptr;
    bytes=std::size_t(gListSlots)*kListWords*sizeof(u32);
    return gListMemory;
}

void finish() {
    if (!gThread) return;
    waitBuilt(gStep);
    const unsigned pictures = gInStep ? record().firstPicture : gPictures; // Those of an unfinished step do not come yet
    if (pictures) device::waitList(pictures - 1, device::Waiter::Game);
}

bool watchVeil(bool on) {
    for (auto& w : gWatched) if (on && !w) { w = static_cast<u16*>(device::linear(400 * 240 * 2, 128)); if (!w) return false; }
    gLoudTriangles = gLoudDraws = 0;
    for (auto& n : gWatchedStep) n = 0;
    return gWatching = on;
}
Loud loudPixels() {
    Loud l{0, 0, 0, gLoudTriangles, gLoudDraws, nullptr};
    const unsigned at = gStep - 3;
    if (!gWatching || gStep < 4 || gWatchedStep[at & 3] != at || !waitDrawn(at)) return l;
    const u16* p = gWatched[at & 3];
    GSPGPU_InvalidateDataCache(p, 400 * 240 * 2);
    l.picture = p;
    for (unsigned x = 0; x < 400; ++x)
        for (unsigned y = 0; y < 240; ++y, ++p)
            if ((*p >> 11) >= 27 && (*p >> 5 & 63) <= 14 && (*p & 31) >= 27) ++l.pixels, l.x = x, l.y = 239 - y;
    return l;
}

unsigned refreshes() { return device::refreshes(); }
void holdPictures(unsigned refreshes) { gHold = refreshes; }
void waitRefresh(unsigned count) { if (gThread) device::waitRefresh(count); } // Nobody counts them when it has stopped

bool inStep() { return gInStep; }
void* keepBytes(std::size_t size) { return gInStep ? record().bytes(size) : nullptr; }
void* vertexBytes(std::size_t size) { return gInStep ? record().vertexBytes(size) : nullptr; }
native::Image* keepImage(native::PixelFormat format, unsigned widthLog2, unsigned heightLog2) {
    if (!gInStep || widthLog2 < 3 || heightLog2 < 3 || widthLog2 > 10 || heightLog2 > 10 ||
        unsigned(format) > unsigned(native::PixelFormat::ETC1A4)) return nullptr;
    const std::size_t size = (std::size_t(native::bitsPerPixel(format)) << (widthLog2 + heightLog2)) / 8;
    auto* image = keep<native::Image>();
    auto* room = static_cast<std::uint8_t*>(vertexBytes(size + native::kGpuAlign - 32));
    if (!image || !room) return nullptr;
    room += -reinterpret_cast<std::uintptr_t>(room) & (native::kGpuAlign - 1);
    *image = {};
    image->format = format;
    image->alpha = 2;
    image->width = std::uint16_t(1u << widthLog2), image->height = std::uint16_t(1u << heightLog2);
    image->widthLog2 = std::uint8_t(widthLog2), image->heightLog2 = std::uint8_t(heightLog2);
    image->dataSize = std::uint32_t(size);
    image->minFilter = image->magFilter = 1;
    image->levels = 1;
    image->data = std::int32_t(room - reinterpret_cast<std::uint8_t*>(image));
    return image;
}

// The next entry of the step that is open.
template <class E> static E* put(Kind kind, bool aside = false) { return gInStep ? record().add<E>(kind, aside) : nullptr; }

void camera(Slot slot, const Matrix& view, const float projection[4][4]) {
    if (!gInStep) return;
    gEye = nullptr;
    auto* e = put<CameraEntry>(Kind::Camera);
    if (!e) return;
    Last& last = gLast[unsigned(slot)];
    if (last.eye && last.step == gStep && !std::memcmp(&last.view, &view, sizeof view) && !std::memcmp(last.projection, projection, sizeof last.projection)) {
        e->eye = last.eye;           // The same again after something else, a drawing on the screen for example
        std::copy(last.origin, last.origin + 3, gOrigin);
        std::copy(last.place, last.place + 3, gEyePlace);
        gWorld = last.world;
        gEye = e->eye;
        return;
    }
    auto* eye = keep<Eye>();
    if (!eye) {
        e->eye = &kLostEye;
        return;
    }
    Matrix back = kUnit;
    const bool turned = inverse(view, back);
    const float place[3]{back.m[0][3], back.m[1][3], back.m[2][3]};
    eye->view = view;
    std::memcpy(eye->projection, projection, sizeof eye->projection);
    eye->moves = turned && last.there && last.step + 1 == gStep && !jumped(last, view, place);
    eye->before = last.view;
    std::memcpy(eye->projectionBefore, last.projection, sizeof last.projection);
    eye->flat = false;
    e->eye = last.eye = eye;
    last.view = view;
    std::copy(place, place + 3, last.place);
    std::copy(place, place + 3, gEyePlace);
    std::memcpy(last.projection, projection, sizeof last.projection);
    last.step = gStep;
    last.there = turned;

    // The origin moves in long steps: a multiple of 64 has no digits that a sum would lose.
    struct World { Pose pose; Matrix matrix; };
    auto* world = turned ? keep<World>() : nullptr;
    for (int i = 0; i < 3; ++i) gOrigin[i] = world ? std::nearbyint(place[i] / 64) * 64 : 0;
    gWorld = &gUnitWorld;
    if (world) {
        world->matrix = kUnit;
        for (int i = 0; i < 3; ++i) world->matrix.m[i][3] = gOrigin[i];
        world->pose = {&world->matrix, nullptr, nullptr, 1, false, false, 0, 0};
        gWorld = &world->pose;
    }
    std::copy(gOrigin, gOrigin + 3, last.origin);
    gEye = eye;
    last.world = gWorld;
    if (slot == Slot::Scene) veilsOf(view, record().veil);
}

bool lens(float (&eye)[3], float (&ahead)[3], float& pixel) {
    if (!gInStep || !gEye || gEye->flat || !(gEye->projection[1][1] > 0)) return false;
    const auto& v = gEye->view.m;
    for (unsigned i = 0; i < 3; ++i) {
        eye[i] = -(v[0][i] * v[0][3] + v[1][i] * v[1][3] + v[2][i] * v[2][3]) - gOrigin[i];
        ahead[i] = -v[2][i];
    }
    pixel = 2 / (gEye->projection[1][1] * device::kScreenHeight);
    return true;
}

void flat(const float projection[4][4]) {
    if (!gInStep) return;
    gEye = nullptr;
    auto* e = put<CameraEntry>(Kind::Camera);
    if (!e) return;
    auto* eye = keep<Eye>();
    if (!eye) {
        e->eye = &kLostEye;
        return;
    }
    *eye = {};
    eye->view = eye->before = kUnit;
    std::memcpy(eye->projection, projection, sizeof eye->projection);
    eye->flat = true;
    e->eye = gEye = eye;
    gOrigin[0] = gOrigin[1] = gOrigin[2] = 0;
    gWorld = &gUnitWorld;
}

void viewport(float x, float y, float width, float height) {
    if (auto* e = put<ViewportEntry>(Kind::Viewport)) e->x = x, e->y = y, e->width = width, e->height = height;
}

void scissor(int x, int y, int width, int height) {
    auto* e = put<ScissorEntry>(Kind::Scissor);
    if (!e) return;
    const auto right = std::int64_t(x) + width, bottom = std::int64_t(y) + height;
    if (width <= 0 || height <= 0 || right <= 0 || bottom <= 0 ||
        x >= int(device::kScreenWidth) || y >= int(device::kScreenHeight)) {
        e->x = e->y = e->width = e->height = 0;
        return;
    }
    const int x0 = std::clamp(x, 0, int(device::kScreenWidth) - 1), y0 = std::clamp(y, 0, int(device::kScreenHeight) - 1);
    const int x1 = int(std::min<std::int64_t>(right, device::kScreenWidth));
    const int y1 = int(std::min<std::int64_t>(bottom, device::kScreenHeight));
    e->x = std::int16_t(x0), e->y = std::int16_t(y0), e->width = std::int16_t(x1 - x0), e->height = std::int16_t(y1 - y0);
}

static bool gActors;
void actors(bool on) { gActors = on; }
unsigned gFaint;
void faintLater() { if (gInStep) record().setAside(); }
void faintNow() { if (gInStep) record().takeAside(); }

static bool faint(const Pose& pose) { return pose.seen && pose.seen < 255; } // 0: only its shadow is wanted
void mesh(const Surface* surface, const Pose* pose, const native::Model& model, unsigned shape) {
    if (!gInStep || !surface || !pose || !surface->look || !pose->now || shape >= model.shapeCount) return;
    gFaint += faint(*pose);
    auto* e = put<MeshEntry>(Kind::Mesh, faint(*pose));
    if (!e) return;
    e->surface = surface;
    e->pose = pose;
    e->model = &model;
    e->shape = std::uint16_t(shape);
    e->actor = gActors;
    if (pose->still && gEye && gEye == gLast[unsigned(Slot::Scene)].eye) gatherScenery(*surface, *pose, model, shape);
}

void copies(const Surface* surface, const Pose* pose, const native::Model& model) {
    if (!gInStep || !surface || !pose || !surface->look || !pose->now || !pose->count || !model.shapeCount) return;
    gFaint += faint(*pose);
    auto* e = put<MeshEntry>(Kind::Copies, faint(*pose));
    if (!e) return;
    e->surface = surface;
    e->pose = pose;
    e->model = &model;
    e->shape = 0;
    e->actor = false;
}

const Pose* eye() {
    static Pose kept{&kUnit, nullptr, nullptr, 1, true, false, 0, 0};
    return &kept;
}

static BatchEntry* addBatch(const Surface* surface, const Pose* pose, Primitive primitive, std::uint16_t flags, unsigned stride, const void* vertices, unsigned count) {
    if (!surface || !pose || !surface->look || !pose->now || !vertices || !count) return nullptr;
    auto* e = put<BatchEntry>(Kind::Batch);
    if (!e) return nullptr;
    e->surface = surface;
    e->pose = pose;
    e->vertices = vertices;
    e->indices = nullptr;
    e->behind = nullptr;
    e->count = count;
    e->flags = flags;
    e->stride = std::uint8_t(stride);
    e->primitive = primitive;
    return e;
}
void batch(const Surface* surface, const Pose* pose, Primitive primitive, std::uint16_t flags, unsigned stride, const void* vertices, unsigned count) {
    addBatch(surface, pose, primitive, flags, stride, vertices, count);
}
void batch(const Surface* surface, const Pose* pose, Primitive primitive, std::uint16_t flags, unsigned stride, const void* vertices, unsigned count, const Behind& behind) {
    auto* const e = addBatch(surface, pose, primitive, flags, stride, vertices, count);
    if (!e) return;
    if (auto* const kept = keep<Behind>()) *kept = behind, e->behind = kept;
}
void batch(const Surface* surface, const Pose* pose, std::uint16_t flags, unsigned stride, const void* vertices, const std::uint16_t* indices, unsigned count) {
    if (!indices) return;
    if (auto* e = addBatch(surface, pose, Primitive::Triangles, flags, stride, vertices, count)) e->indices = indices;
}

const Surface* keepSurface(const Surface& surface) {
    if (gKept && !std::memcmp(gKept, &surface, sizeof surface)) return gKept;
    auto* s = keep<Surface>();
    if (!s) return nullptr;
    *s = surface;
    return gKept = s;
}

void* quads(const Surface* surface, const Pose* pose, std::uint16_t flags, unsigned stride, unsigned count) {
    if (!count || count > kMostQuads || !stride || stride > kMostStride) return nullptr;
    const std::size_t size = 4 * count * stride;
    if (!surface || !surface->look || !pose || size > kQuadRoom) return gNowhere;
    if (size > gQuadsLeft) {
        gQuads = static_cast<std::uint8_t*>(vertexBytes(kQuadRoom));
        gQuadsLeft = gQuads ? kQuadRoom : 0;
        gQuadEntry = nullptr;
        if (!gQuads) return gNowhere;
    }
    std::uint8_t* v = gQuads;
    BatchEntry* const e = gQuadEntry;
    if (e && record().isLast(e) && !e->indices && e->surface == surface && e->pose == pose && e->flags == flags) e->count += 4 * count;
    else {
        gQuadEntry = addBatch(surface, pose, Primitive::Quads, flags, stride, v, 4 * count);
        if (!gQuadEntry) return gNowhere;
    }
    gQuads += size;
    gQuadsLeft -= size;
    return v;
}

void* shared(const Surface* surface, const Pose* pose, std::uint16_t flags, unsigned stride, unsigned count, const std::uint16_t* pattern, unsigned indices) {
    if (!count || count > kMostShared || !stride || stride > kMostStride || !pattern ||
        !indices || indices > kMostPattern || indices % 6) return nullptr;
    const std::size_t size = count * stride;
    if (!surface || !surface->look || !pose) return gNowhere;
    if (size > gQuadsLeft) {
        gQuads = static_cast<std::uint8_t*>(vertexBytes(kQuadRoom));
        gQuadsLeft = gQuads ? kQuadRoom : 0;
        gQuadEntry = nullptr;
        if (!gQuads) return gNowhere;
    }
    if (indices > gSharedLeft) {
        gShared = static_cast<std::uint16_t*>(vertexBytes(kSharedRoom * sizeof(std::uint16_t)));
        gSharedLeft = gShared ? kSharedRoom : 0;
        gQuadEntry = nullptr;
        if (!gShared) return gNowhere;
    }
    std::uint8_t* const v = gQuads;
    BatchEntry* e = gQuadEntry;
    if (e && record().isLast(e) && e->indices && e->surface == surface && e->pose == pose && e->flags == flags) e->count += indices;
    else {
        gQuadEntry = e = addBatch(surface, pose, Primitive::Triangles, flags, stride, v, indices);
        if (!e) return gNowhere;
        e->indices = gShared;
        gSharedFirst = 0;
    }
    // Two numbers at a time. A draw never leaves the room of 20 KB it began in, so its numbers stay far below 65536.
    const std::uint32_t first = gSharedFirst * 0x10001;
    gSharedFirst += count;
    for (unsigned i = 0; i < indices; i += 2) {
        std::uint32_t pair;
        std::memcpy(&pair, pattern + i, sizeof pair);
        pair += first;
        std::memcpy(gShared + i, &pair, sizeof pair);
    }
    gShared += indices;
    gSharedLeft -= indices;
    gQuads += size;
    gQuadsLeft -= size;
    return v;
}

bool unseen(const float (&place)[3], const float (&way)[3], float radius, bool mayStay) {
    if (!gEye) return false;
    if (gSightEye != gEye)
        gSight.set(*gEye, gOrigin, record().pictures), gSightEye = gEye;
    return gSight.misses(place, way, radius, mayStay);
}

void directMist(bool direct) { gDirectMist = direct; }

MovingVertex* mistQuads(const Surface* surface, unsigned count) {
    // Group the overlay separately so it never inherits other batched quads.
    if (gDirectMist || !gFixed.mist || count < 48)
        return quads<MovingVertex>(surface, world(), count);
    auto* v = static_cast<MovingVertex*>(vertexBytes(4 * count * sizeof(MovingVertex)));
    auto* e = addBatch(surface, world(), Primitive::Quads, MovingVertex::kFlags, sizeof(MovingVertex), v, 4 * count);
    if (!e) return reinterpret_cast<MovingVertex*>(gNowhere);
    e->kind = Kind::Mist;
    return v;
}

void copyPicture(Copy copy, float x, float y, float width, float height, bool keep) {
    if (gCopies == kMostCopies) return;
    auto* e = put<CopyEntry>(Kind::Copy);
    if (!e) return;
    ++gCopies;
    e->copy = copy;
    e->keep = keep;
    e->looked = e->shown = false;
    e->x = x, e->y = y, e->width = width, e->height = height;
}

constexpr float kUpright[4][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
static void silhouetteEntry(unsigned number) {
    if (auto* e = put<SilhouetteEntry>(Kind::Silhouette)) e->number = std::uint8_t(number);
}
void silhouette(unsigned number) {
    if (!gInStep) return;
    const auto tile = atlas::tile(number);
    if (number == kSilhouettes || number >= atlas::gcSmall + 16 ||
        tile.x + tile.w > gFixed.silhouettes->width || tile.y + tile.h > 512) return;
    static constexpr native::Look look = hand::look({{hand::keep(hand::Fixed), hand::keep(hand::Fixed), hand::Nothing}});
    static constexpr Surface empty = hand::surface(look, hand::pixels(hand::Opaque, hand::NoDepth));
    silhouetteEntry(number);
    flat(kUpright);
    auto* v = quads<PlainVertex>(&empty, eye());
    if (!v) return;
    for (unsigned i = 0; i < 4; ++i) v[i] = {i == 1 || i == 2 ? 1.f : -1.f, i < 2 ? 1.f : -1.f, -0.5f, {0, 0, 0, 0}};
}
void picture() { silhouetteEntry(kSilhouettes); }
const native::Image* silhouettes() { return gFixed.silhouettes; }

const char* unsound() {
    static char line[160];
    static unsigned told;
    const Unsound u = unsoundThings();
    if (u.batches + u.matrices == told) return nullptr;
    told = u.batches + u.matrices;
    std::snprintf(line, sizeof line, "left out for the GPU's sake: %u shapes, %u matrices; the last shape: image %ux%u, flags %x, corner %u, at %.0f %.0f %.0f\n", u.batches, u.matrices,
                  u.width, u.height, u.flags, u.vertex, double(u.place[0]), double(u.place[1]), double(u.place[2]));
    return line;
}
void* lasting(std::size_t size) { return device::linear(size, 128); }
bool hdReady() { return gFixed.glow[device::kGlows - 1]; }
void hd(const Hd& mode) {
    if (!gInStep || !hdReady()) return;
    auto& settings = record().hd;
    settings = mode;
    settings.lamps = std::min(mode.lamps, Hd::kLamps);
    settings.lids = std::min(mode.lids, Hd::kLids);
    settings.glow = std::min(mode.glow, Hd::kGlowLimit);
}
void configureCulling(bool bounds, bool faces, bool soft) {
    if (!gInStep) return;
    record().jointBounds = bounds;
    record().faceCulling = faces;
    record().softIndoors = soft;
}
void brighten(bool glow) {
    if (!gInStep) return;
    if (record().hd.gain <= 0 && record().hd.glow <= 0 && record().hd.corners <= 0) return;
    if (auto* e = put<BrightenEntry>(Kind::Brighten)) e->glow = glow;
}

unsigned askDepth(float x, float y) {
    Record& r = record();
    if (!gInStep || !std::isfinite(x) || !std::isfinite(y) || r.questions == kMostDepths) return ~0u;
    const unsigned column = unsigned(std::clamp(x, 0.f, float(device::kScreenWidth - 1))), row = unsigned(std::clamp(y, 0.f, float(device::kScreenHeight - 1)));
    const unsigned question = device::ask(column, row);
    if (!r.questions++) r.firstQuestion = question;
    return question;
}
bool depthAnswer(unsigned question, std::uint32_t& depth) { return question != ~0u && device::answer(question, depth); }

void readPicture(std::uint16_t* pixels) {
    if (!gInStep || !pixels) return;
    if (auto* e = put<ReadEntry>(Kind::Read)) e->to = pixels, e->first = e->columns = 0;
}
void readMarks(std::uint32_t* pixels, unsigned firstColumn, unsigned columns) {
    if (!gInStep || !pixels || !columns || (firstColumn | columns) & 7 ||
        firstColumn >= device::kScreenWidth || columns > device::kScreenWidth - firstColumn) return;
    if (auto* e = put<ReadEntry>(Kind::Read)) e->to = pixels, e->first = std::uint16_t(firstColumn), e->columns = std::uint16_t(columns);
}
std::uint8_t markAt(const std::uint32_t* pixels, unsigned column, unsigned y) { return std::uint8_t(pixels[device::depthWord(column, y)] >> 24); }
bool drawn(unsigned step) {
    if (int(gBuilt - step) <= 0) return false;
    const unsigned back = gStep - step;
    if (back > gStepSlots || (back == gStepSlots && gInStep)) return true; // Its memory is in use again
    if (back > gStep) return true; // lastUse() before the first step of a session. No list uses anything
    const Record& r = gRecords[stepSlot(step)];
    return int(device::listsDone() - (r.firstPicture + r.pictures)) >= 0;
}

unsigned lastUse() { return gInStep ? gStep : gStep - 1; }
namespace {
struct PendingFence {
    std::atomic<unsigned> count{}, total{}, peak{};
};
PendingFence waits[unsigned(Fence::Count)];
std::atomic<bool> samplingWaits{};
}

FenceTimes collectFenceTimes(bool begin) {
    samplingWaits.store(false,std::memory_order_relaxed);
    FenceTimes times{};
    for (unsigned n=0;n<unsigned(Fence::Count);++n) {
        auto& pending=waits[n];
        times.item[n]={pending.count.exchange(0),pending.total.exchange(0),pending.peak.exchange(0)};
    }
    if (begin) samplingWaits.store(true,std::memory_order_relaxed);
    return times;
}

bool waitForResource(unsigned step,Fence source) {
    if (int(gStep - step) <= 0) return drawn(step);
    if (drawn(step)) return true;
    const auto began=samplingWaits.load(std::memory_order_relaxed) ? svcGetSystemTick() : 0;
    do {
        if (device::stalled()) return false;
        svcSleepThread(300'000);
    } while (!drawn(step));
    if (began && samplingWaits.load(std::memory_order_relaxed)) {
        const unsigned us=unsigned(double(svcGetSystemTick()-began)*1000./kTicksPerMs);
        auto& pending=waits[unsigned(source)];
        pending.count.fetch_add(1,std::memory_order_relaxed);
        pending.total.fetch_add(us,std::memory_order_relaxed);
        unsigned high=pending.peak.load(std::memory_order_relaxed);
        while (us>high && !pending.peak.compare_exchange_weak(high,us,std::memory_order_relaxed)) {}
    }
    return true;
}
bool waitDrawn(unsigned step) { return waitForResource(step,Fence::Storage); }

bool stopped() { return device::stalled(); }

void clearColor(std::uint32_t rgba) { if (gInStep) record().clear = rgba; }

bool capture(std::uint8_t* pixels) { return device::capture(pixels); }
bool captureNumbered(std::uint8_t* pixels, unsigned& shown) { return device::capture(pixels, &shown); }

Numbers numbers(bool startInterval) {
    const device::Times t = device::times(startInterval);
    LightLock_Lock(&gStatsLock);
    const StepStats step = gStepStats;
    const BuildStats build = gBuildStats;
    LightLock_Unlock(&gStatsLock);
    Numbers n{};
    n.timedPictures = t.timed;
    n.gpuTotal=t.gpuTotal; n.buildTotal=t.buildTotal;
    n.gpuLate=t.gpuLate; n.buildOver=t.buildOver; n.gpuOver=t.gpuOver;
    n.peakBuildMs = t.peakBuild, n.peakGpuMs = t.peakGpu;
    n.peakClearMs = t.slowest.clear;
    n.peakListMs = t.slowest.list;
    n.peakCopyMs = t.slowest.copies;
    n.peakTransferMs = t.slowest.transfer;
    n.buildMs = t.displayed.build;
    n.gpuMs = t.displayed.gpu();
    n.clearMs = t.displayed.clear, n.transferMs = t.displayed.transfer;
    n.draws = build.draws, n.triangles = build.triangles, n.culledTriangles = build.culled, n.words = build.words;
    n.recordBytes = step.recordBytes, n.vertexBytes = step.vertexBytes;
    n.pictures = t.shown, n.late = t.late;
    std::copy(t.held, t.held + 7, n.held);
    n.refreshTick = t.refreshTick;
    n.lost = step.lost + build.lost, n.crooked = build.crooked;
    std::copy(t.interrupts, t.interrupts + 6, n.interrupts);
    const auto& v = build.video;
    n.images = v.images, n.meshes = v.meshes, n.imageBytes = v.imageBytes, n.meshBytes = v.meshBytes, n.freeBytes = v.freeBytes;
    return n;
}

} // namespace render

void citrogx::hd::Plan::apply() const {
    ::render::hd(scene);
    ::render::configureCulling(jointBounds, faceCulling, softIndoors);
}
