// What the scenery hides, for the game (which need not draw it) and for the painter (which need not send it).
#include "veil.hpp"
#include "frustum.hpp"
#include "veiling.hpp"

#include <iterator>
#include <3ds.h>
#include <cstdio>
#include <cstdlib>

namespace render {
namespace {
using namespace native;

// The painter works at most two steps behind the game and reads the picture of its step and of the one before.
constexpr unsigned kVeils = 5;
Veil gVeils[kVeils];
unsigned gVeil, gVeilStep[kVeils];
bool gAny;

// Solid pieces of the rooms that are there, known since they were first drawn: what comes into view as the eye turns
// hides at once. One that the eye saw and the game did not draw is not there any more.
struct Piece { Matrix at; const Model* model; unsigned drawn; int rank; u16 shape; bool back, looked; int cone; }; // rank, cone: below 0 none
constexpr unsigned kPieces = 384;
Piece gPiece[kPieces];
unsigned gPieces;
// Their triangles, in each cluster the largest first
constexpr unsigned kRanks = 24 * 1024;
u16* gRank;
u8* gSize;
unsigned gRanks;
float gLeast = 1e-4f;                // The smallest triangle that is taken: its area through its distance squared

int rankAll(const u8* base, const Model& model, const Shape& s) {
    if (!gRank && (gRank = static_cast<u16*>(std::malloc(kRanks * 3)))) gSize = reinterpret_cast<u8*>(gRank + kRanks);
    const unsigned triangles = s.indexCount / 3;
    if (!gRank || gRanks + triangles > kRanks) return -1;
    const int first = int(gRanks);
    gRanks += triangles;
    const auto* index = reinterpret_cast<const u16*>(base + s.indices);
    const auto area = [&](unsigned t) {
        const float* v[3];
        for (unsigned i = 0; i < 3; ++i) v[i] = reinterpret_cast<const float*>(base + s.vertices + index[3 * t + i] * s.stride);
        const float x = v[1][0] - v[0][0], y = v[1][1] - v[0][1], z = v[1][2] - v[0][2], a = v[2][0] - v[0][0], b = v[2][1] - v[0][1], c = v[2][2] - v[0][2];
        const float p = y * c - z * b, q = z * a - x * c, r = x * b - y * a;
        return std::sqrt(p * p + q * q + r * r) / 2;
    };
    const auto one = [&](unsigned from, unsigned count) {
        static u32 pair[1024];
        u16* rank = gRank + first + from;
        u8* size = gSize + first + from;
        if (count > std::size(pair)) {    // Too long to sort here: as it is
            for (unsigned i = 0; i < count; ++i) rank[i] = u16(i), size[i] = 255;
            return;
        }
        for (unsigned i = 0; i < count; ++i) pair[i] = u32(Veil::sizeOf(area(from + i))) << 16 | i;
        std::sort(pair, pair + count, [](u32 a, u32 b) { return a > b; });
        for (unsigned i = 0; i < count; ++i) rank[i] = u16(pair[i]), size[i] = u8(pair[i] >> 16);
    };
    const auto* cluster = reinterpret_cast<const Cluster*>(base + model.clusters) + s.firstCluster;
    if (!s.clusterCount) one(0, triangles);
    else for (unsigned k = 0; k < s.clusterCount; ++k) one(cluster[k].firstIndex / 3, cluster[k].indexCount / 3);
    return first;
}

struct Choice { float weight, square; const Piece* piece; u16 front; u32 first, count; float center[3], extent[3]; };
constexpr unsigned kChoices = 512;
Choice gChoice[kChoices];
u16 gOrder[kChoices];
Matrix gFront[kPieces];
VeilStats gStats;
// Steps in which it hid next to nothing. After kPatience it sleeps for kSleep steps, then tries for kTries: the first
// has no step before it, and the painter tells two steps later what it left out.
constexpr unsigned kPatience = 30, kSleep = 14, kTries = 6;
unsigned gVain;
} // namespace
// Of the scenery, in a step. In 32 rooms of all kinds 4000 left out 2 % more triangles than 1000, and the step was 8 %
// longer for it, a third in some: the largest ones hide nearly all that can be hidden.
unsigned gMostTriangles;
std::atomic<unsigned> gVeiledTriangles;
namespace {

// Which way the triangles of a cluster look: all of them within an angle around `way`, whose cosine is `least`.
struct Cone { std::int8_t way[3]; std::int8_t least; }; // Of 127; least -128: all around
constexpr unsigned kCones = 1024;
Cone gCone[kCones];
unsigned gCones;
float gWorth = 1;                    // How much of the time is worth spending here: little where nothing is hidden
unsigned gFound;

const Veil* now() { return gAny && gVeilStep[gVeil] == step() + 1 && gVeils[gVeil].ready() ? &gVeils[gVeil] : nullptr; }
// The halfway picture is seen from between two eyes. Where they lie far apart, something hidden from both can show there.
constexpr float kJump = 70;
float gEye[kVeils][3];
bool gJumped;
const Veil* before() { return !gJumped && gVeils[(gVeil + kVeils - 1) % kVeils].ready() ? &gVeils[(gVeil + kVeils - 1) % kVeils] : nullptr; }
} // namespace

static int conesOf(const u8* base, const Model& model, const Shape& s) {
    const unsigned count = std::max<unsigned>(s.clusterCount, 1);
    if (gCones + count > kCones) return -1;
    const int first = int(gCones);
    gCones += count;
    const auto* index = reinterpret_cast<const u16*>(base + s.indices);
    const auto* cluster = reinterpret_cast<const Cluster*>(base + model.clusters) + s.firstCluster;
    for (unsigned k = 0; k < count; ++k) {
        const unsigned from = s.clusterCount ? cluster[k].firstIndex : 0, to = from + (s.clusterCount ? cluster[k].indexCount : s.indexCount);
        const auto way = [&](unsigned i, float* n) {
            const float* v[3];
            for (unsigned c = 0; c < 3; ++c) v[c] = reinterpret_cast<const float*>(base + s.vertices + index[i + c] * s.stride);
            const float x = v[1][0] - v[0][0], y = v[1][1] - v[0][1], z = v[1][2] - v[0][2], a = v[2][0] - v[0][0], b = v[2][1] - v[0][1], c = v[2][2] - v[0][2];
            n[0] = z * b - y * c, n[1] = x * c - z * a, n[2] = y * a - x * b; // Front faces turn clockwise
            const float l = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
            if (l < 1e-3f) return false;
            for (unsigned c = 0; c < 3; ++c) n[c] /= l;
            return true;
        };
        float sum[3]{}, n[3];
        for (unsigned i = from; i + 2 < to; i += 3) if (way(i, n)) for (unsigned c = 0; c < 3; ++c) sum[c] += n[c];
        const float l = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
        Cone& cone = gCone[first + int(k)];
        cone = {{0, 0, 0}, -128};
        if (l < 1e-3f) continue;
        for (float& c : sum) c /= l;
        float least = 1;
        for (unsigned i = from; i + 2 < to; i += 3) if (way(i, n)) least = std::min(least, n[0] * sum[0] + n[1] * sum[1] + n[2] * sum[2]);
        for (unsigned c = 0; c < 3; ++c) cone.way[c] = std::int8_t(std::lround(sum[c] * 127));
        cone.least = std::int8_t(std::clamp(std::floor(least * 127) - 2, -127.f, 127.f));
    }
    return first;
}

void gatherScenery(const Surface& s, const Pose& pose, const Model& model, unsigned shape) {
    if (!pose.still || pose.eye || pose.seen < 255) return;
    // They come in the same order in every step
    static unsigned guess;
    for (unsigned i = 0; i < gPieces; ++i) {
        if (++guess >= gPieces) guess = 0;
        if (gPiece[guess].model == &model && gPiece[guess].shape == shape) { gPiece[guess].drawn = step(); return; }
    }
    if (gPieces == kPieces) return;
    const auto& p = s.pixel;
    // Every pixel of it covers what is behind it
    const u32 test = p.alphaTest;
    if (p.blend != kCover || p.operation != kBlending || s.marks != Marks::None || p.cull > u32(Cull::Back) ||
        (p.depth & (1 | kWriteDepth)) != (1 | kWriteDepth) || (test & 1 && (test >> 4 & 7) != u32(Compare::Always))) return;
    const auto* base = reinterpret_cast<const u8*>(&model);
    const Shape& g = reinterpret_cast<const Shape*>(base + model.shapes)[shape];
    if (g.matrixKind || g.flags & ShapeSkin || g.groupCount != 1 || !g.indexCount || !(g.extent[0] > 0 || g.extent[1] > 0 || g.extent[2] > 0)) return;
    if (std::max(g.extent[0], std::max(g.extent[1], g.extent[2])) < 100) return; // Too small to hide anything
    const Group& group = reinterpret_cast<const Group*>(base + model.groups)[g.firstGroup];
    Matrix at = pose.now[reinterpret_cast<const u16*>(base + model.matrixTable)[group.firstMatrix]];
    const auto& m = at.m;
    const float turned = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) - m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) + m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    if (!(turned > 0)) return;       // Mirrored: its faces look the other way
    float origin[3];
    apply(at, g.origin, origin);
    for (unsigned i = 0; i < 3; ++i) at.m[i][3] = origin[i];
    gPiece[gPieces++] = {at, &model, step(), rankAll(base, model, g), u16(shape), p.cull == u32(Cull::Back), false, conesOf(base, model, g)};
}

void forgetScenery() {
    gPieces = gRanks = gCones = 0;
}

// The renderer has stopped: its steps count from the start again, and nobody reads the veils any more.
void forgetVeils() {
    forgetScenery();
    for (auto& v : gVeils) v.forget();
    for (auto& s : gVeilStep) s = 0;
    gAny = gJumped = false;
    gVain = gFound = 0;
    gWorth = 1;
    gStats = {};
    gVeiledTriangles = 0;
}

void lookAround(const Matrix& view, const float projection[4][4], float bars) {
    if (gHdTry == 252) {
        gAny = false, gPieces = gRanks = gCones = 0;
        for (auto& v : gVeils) v.forget();
        return;
    }
    if (gVeilStep[gVeil] == step() + 1) { // The same step once more: the eye was set again
        if (!gAny || !std::memcmp(&gVeils[gVeil].view(), &view, sizeof view)) return;
    } else {
        gVeil = (gVeil + 1) % kVeils;
    }
    if (Matrix world; inverse(view, world)) { // Against the eye of the last step that was drawn; some are left out
        const unsigned last = (gVeil + kVeils - 1) % kVeils;
        const Matrix& then = gVeils[last].view();
        float far = 0, turn = 0;     // turn: twice the cosine of the angle between the two and one more
        for (unsigned i = 0; i < 3; ++i) gEye[gVeil][i] = world.m[i][3], far += (gEye[gVeil][i] - gEye[last][i]) * (gEye[gVeil][i] - gEye[last][i]);
        for (unsigned r = 0; r < 3; ++r) for (unsigned c = 0; c < 3; ++c) turn += view.m[r][c] * then.m[r][c];
        gJumped = far > kJump * kJump || (turn - 1) / 2 < .9f; // 25 degrees
    }
    // Where it hides next to nothing for a while, it is made in a few steps out of many, until it finds something again.
    // Without it everything is drawn, so that nothing can come late or be missing.
    gFound += gVeiledTriangles.exchange(0, std::memory_order_relaxed) / 50;
    const bool useful = gFound >= 6, tested = gHdTry == 253 || gHdTry == 254;
    gWorth = std::clamp(gWorth + (gFound >= 3 ? .34f : -.01f), .5f, 1.f);
    gFound = 0;
    if (tested || useful) gVain = 0;
    else if (++gVain >= kPatience + kSleep) gVain = kPatience - kTries;
    if (gVain >= kPatience) {
        gVeilStep[gVeil] = step() + 1;
        float p[4][4];
        std::memcpy(p, projection, sizeof p);
        gVeils[gVeil].aim(view, p);
        gAny = false, gStats = {};
        return;
    }
    gVeilStep[gVeil] = step() + 1;
    const u64 start = svcGetSystemTick();
    Veil& veil = gVeils[gVeil];
    float p[4][4];
    std::memcpy(p, projection, sizeof p);
    veil.look(view, p);
    veil.bars(bars);
    gAny = true;
    gStats = {};
    if (!gMostTriangles) {
        bool isNew = false;
        APT_CheckNew3DS(&isNew);
        gMostTriangles = isNew ? 1200 : 700;
    }
    if (!veil.good()) { veil.forget(); return; }
    Frustum frustum;
    frustum.set(p);
    unsigned choices = 0;
    float eye[3];                    // In the places of the piece at hand
    const auto choose = [&](const Piece& piece, unsigned n, u32 first, u32 count, const float* center, const float* extent, unsigned part) {
        if (choices == kChoices) return;
        if (piece.back && piece.cone >= 0) { // All of it looks away
            const Cone& cone = gCone[piece.cone + int(part)];
            if (cone.least > 0) {
                float to[3], along = 0, square = 0, around = 0;
                for (unsigned i = 0; i < 3; ++i) to[i] = center[i] - eye[i], along += to[i] * cone.way[i], square += to[i] * to[i], around += extent[i] * extent[i];
                along /= 127, around = std::sqrt(around);
                // Every direction from the eye to it lies within asin(around / far) of `to`; every face within the cone
                const float far = std::sqrt(square), least = float(cone.least) / 127, open = std::sqrt(1 - least * least);
                if (far > around && along > far * open + around) return;
            }
        }
        // How large it looks: its size through how near its nearest point is
        const auto& m = gFront[n].m;
        float deep = 0, size = 0;
        for (unsigned i = 0; i < 3; ++i) deep += std::fabs(m[2][i]) * extent[i], size += extent[i] * extent[i];
        const float middle = -(m[2][0] * center[0] + m[2][1] * center[1] + m[2][2] * center[2] + m[2][3]);
        const float nearest = std::max(middle - deep, 30.f);
        const float weight = size / (nearest * nearest);
        if (weight < .0004f) return;
        Choice& c = gChoice[choices];
        c = {weight, nearest * nearest, &piece, u16(n), first, count, {center[0], center[1], center[2]}, {extent[0], extent[1], extent[2]}};
        gOrder[choices] = u16(choices);
        ++choices;
    };
    for (unsigned n = 0; n < gPieces; ++n) {
        if (gPiece[n].looked && gPiece[n].drawn + 1 < step()) { // Seen in the last step, and not drawn
            gPiece[n--] = gPiece[--gPieces];
            continue;
        }
        Piece& piece = gPiece[n];
        const auto* base = reinterpret_cast<const u8*>(piece.model);
        const Shape& s = reinterpret_cast<const Shape*>(base + piece.model->shapes)[piece.shape];
        gFront[n] = product(view, piece.at);
        Frustum::Planes planes;
        piece.looked = !frustum.rejects(gFront[n].m, s.extent, planes);
        if (!piece.looked) continue;
        static constexpr float zero[3]{};
        Matrix back;
        if (!inverse(gFront[n], back)) continue;
        for (unsigned i = 0; i < 3; ++i) eye[i] = back.m[i][3];
        if (!s.clusterCount) { choose(piece, n, 0, s.indexCount, zero, s.extent, 0); continue; }
        const auto* cluster = reinterpret_cast<const Cluster*>(base + piece.model->clusters) + s.firstCluster;
        for (unsigned k = 0; k < s.clusterCount; ++k) {
            const Cluster& c = cluster[k];
            bool outside = false;
            for (unsigned i = 0; i < 6 && !outside; ++i) {
                const float* a = planes[i];
                outside = a[3] + a[0] * c.center[0] + a[1] * c.center[1] + a[2] * c.center[2] +
                          std::fabs(a[0]) * c.extent[0] + std::fabs(a[1]) * c.extent[1] + std::fabs(a[2]) * c.extent[2] < 0;
            }
            if (!outside) choose(piece, n, c.firstIndex, c.indexCount, c.center, c.extent, k);
        }
    }
    // Where it hides little for long, it looks only roughly
    const unsigned most = unsigned(float(gMostTriangles) * gWorth);
    std::sort(gOrder, gOrder + choices, [](u16 a, u16 b) { return gChoice[a].weight > gChoice[b].weight; });
    for (unsigned i = 0; i < choices && veil.triangles() < most; ++i) {
        const Choice& c = gChoice[gOrder[i]];
        const auto* base = reinterpret_cast<const u8*>(c.piece->model);
        const Shape& s = reinterpret_cast<const Shape*>(base + c.piece->model->shapes)[c.piece->shape];
        if (i > 7 && (veil.half(), veil.hides(gFront[c.front], c.center, c.extent, 0))) continue; // Behind others itself
        const auto* index = reinterpret_cast<const u16*>(base + s.indices) + c.first;
        if (c.piece->rank < 0) veil.cover(gFront[c.front], base + s.vertices, s.stride, index, c.count, c.piece->back);
        else {
            const int at = c.piece->rank + int(c.first / 3);
            veil.cover(gFront[c.front], base + s.vertices, s.stride, index, c.count / 3, c.piece->back, gRank + at, gSize + at, Veil::sizeOf(gLeast * c.square));
        }
        ++gStats.pieces;
    }
    // Next time finer or coarser, so that the triangles are as many as there is time for
    const bool full = veil.triangles() >= most;
    gLeast = std::clamp(gLeast * (full ? 1.4f : veil.triangles() < most * 3 / 4 ? .85f : 1.f), 1e-6f, 1.f);
    veil.finish();
    gStats.known = gPieces, gStats.choices = choices;
    gStats.triangles = veil.triangles(), gStats.drawn = veil.drawn();
    gStats.ms = float(double(svcGetSystemTick() - start) / 268111.856);
}

void veilPicture(void (*line)(const char*)) {
    const Veil* a = now();
    for (int y = 0; a && y < Veil::kHigh; ++y) {
        static char text[8 + 3 * Veil::kWide];
        char* to = text + std::snprintf(text, 8, "veil ");
        for (int x = 0; x < Veil::kWide; ++x) {
            const int c = a->cell(x, y), n = c ? std::min(int(Veil::kOne / 20 / float(c)), 4094) : 4095;
            *to++ = char('0' + (n >> 6)), *to++ = char('0' + (n & 63));
        }
        *to++ = '\n', *to = 0;
        line(text);
    }
}

VeilStats veilStats() { return gStats; }

bool unseen(const Matrix* joint, unsigned joints, const native::Model& model) {
    const Veil *a = &gVeils[gVeil], *b = &gVeils[(gVeil + kVeils - 1) % kVeils];
    if (gVeilStep[gVeil] != step() + 1 || gJumped || !a->aimed() || !b->aimed()) return false;
    const auto* base = reinterpret_cast<const u8*>(&model);
    const auto* shape = reinterpret_cast<const Shape*>(base + model.shapes);
    const auto* group = reinterpret_cast<const Group*>(base + model.groups);
    const auto* table = reinterpret_cast<const u16*>(base + model.matrixTable);
    unsigned triangles = 0;
    bool scenery = false;            // Not only because it lies beside the picture
    for (unsigned n = 0; n < model.shapeCount; ++n) {
        const Shape& s = shape[n];
        const unsigned at = table[group[s.firstGroup].firstMatrix];
        if (s.matrixKind || s.groupCount != 1 || at >= joints || !(s.extent[0] > 0 || s.extent[1] > 0 || s.extent[2] > 0)) return false;
        float extent[3];
        // A little more, also for where it was a step ago
        const float more = 20 + .1f * std::max(s.extent[0], std::max(s.extent[1], s.extent[2]));
        for (unsigned i = 0; i < 3; ++i) extent[i] = s.extent[i] + more;
        const Matrix front = product(a->view(), joint[at]);
        const bool hidden = a->hides(front, s.origin, extent, 1);
        scenery |= hidden;
        if (!(hidden || a->misses(front, s.origin, extent, 1)) || !b->misses(product(b->view(), joint[at]), s.origin, extent, 1)) return false;
        triangles += s.indexCount / 3;
    }
    if (scenery) gFound += 1 + triangles / 50;
    ++gStats.models;
    return true;
}

bool veiled(const float (&place)[3], float radius) {
    const Veil *a = now(), *b = before();
    ++gStats.asked;
    if (gHdTry == 254) return true;  // To see that the test sees something
    if (!a || !b || !a->hides(place, radius, 2) || !b->hides(place, radius, 2)) return false;
    ++gStats.hidden, ++gFound;
    return true;
}

bool veiled(const Matrix* at, const float (&low)[3], const float (&high)[3]) {
    const Veil *a = now(), *b = before();
    ++gStats.asked;
    if (gHdTry == 254) return true;  // To see that the test sees something
    if (!a || !b) return false;
    float middle[3], half[3];
    for (unsigned i = 0; i < 3; ++i) middle[i] = (low[i] + high[i]) / 2, half[i] = (high[i] - low[i]) / 2;
    if (!a->hides(at ? product(a->view(), *at) : a->view(), middle, half, 2) ||
        !b->hides(at ? product(b->view(), *at) : b->view(), middle, half, 2)) return false;
    ++gStats.hidden, ++gStats.actors, gFound += 3;
    return true;
}

bool veilsOf(const Matrix& view, const Veil* (&veil)[2]) {
    veil[0] = now(), veil[1] = before();
    if (veil[0] && veil[1] && !std::memcmp(&veil[0]->view(), &view, sizeof view)) return true;
    veil[0] = veil[1] = nullptr;
    return false;
}
} // namespace render
