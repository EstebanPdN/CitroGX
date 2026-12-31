// The pictures of the scene from the sun, which tell what lies in the light.
//
// What never moves is drawn once into four maps, each wider and coarser than the one before. They lie still over the
// world: walking, turning the camera and coming closer change nothing in them, so no shadow swims, steps or pops. A map
// follows the player and the sun only from time to time. Its successor is then drawn next to it in strips, one a step,
// and takes its place when it is whole: no step has to pay for all of it.
//
// The finer ones have a second picture that also shows what moves. Its few pixels are put right in every step. What
// moves reads the first picture: it would stand in its own shadow.
#ifndef WW_RENDER_SUN_MAP_HPP
#define WW_RENDER_SUN_MAP_HPP

#include "device.hpp"
#include "matrix.hpp"
#include "shadow_focus.hpp"
#include "shadow_split.hpp"

#include <iterator>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace render::shadow {

struct Box {                         // Pixels, the last ones as well
    std::uint16_t from[2], to[2];
    bool operator==(const Box& b) const { return !std::memcmp(this, &b, sizeof b); }
    bool meets(const Box& b) const { return from[0] <= b.to[0] && b.from[0] <= to[0] && from[1] <= b.to[1] && b.from[1] <= to[1]; }
};
constexpr unsigned kThings = 64;
// Something that moves, or could, as it was drawn into a map
struct Stirred {
    Box box;
    std::uint32_t key;               // What it is and how it stood
    bool soft;                       // With its soft edge
};

struct Map {
    const native::Image *shade{}, *stir{}; // As a shadow; the same with what moves, if there is one
    std::uint8_t *place{}, *stirPlace{}; // Their pixels
    Stirred thing[kThings];          // What is in the second picture
    unsigned stirred{};
    unsigned size{};                 // Pixels along each side
    float reach{}, deep{};           // Half of its width, half of its depth, in the world
    float least{};                   // What throws a shadow stands at least so far in front of it, in the world
    float ahead{};                   // So much nearer to the sun than the person its depth has its middle
    bool known{};
    bool whole{};                    // It holds all of a room: it need not follow anybody
    bool wide{};                     // It was laid over a boss and the person: all of it is read
    bool hard{};                     // Its edges still have to become soft
    bool softIndoors{};              // The filter it was finished for
    bool copied{};                   // The picture with what moves has everything else of this one, too
    unsigned scenery{};              // Hd::scenery
    std::uint32_t trees{};
    std::uint32_t things{};          // What stood still and was drawn when it was begun
    float right[3]{}, up[3]{}, way[3]{}, held[3]{}, at[3]{};
    Matrix drawn{}, look{};          // From the world to 0 to 1, as it was drawn and as it is read
    Matrix front[2]{};               // From in front of the eye, in both moments
    float low[2]{}, high[2]{};       // What may be read of it, 0 to 1
    float pixel() const { return 2 * reach / float(size); }

    // Lays it around a place. The pixels keep their places in the world as long as the light keeps its direction.
    void aim(const float* light, const float* center) {
        std::copy(light, light + 3, way);
        stationaryGrid(way, right, up);
        // Counted from a place nearby: from the middle of the world, 200000 away on the sea, the smallest turn of the
        // sun would shift all of them by some part of a pixel.
        if (std::fabs(center[0] - held[0]) + std::fabs(center[1] - held[1]) + std::fabs(center[2] - held[2]) > 4 * reach) std::copy(center, center + 3, held);
        const auto whole = [&](const float* v) {
            const float steps = (v[0] * (center[0] - held[0]) + v[1] * (center[1] - held[1]) + v[2] * (center[2] - held[2])) / pixel();
            return along(v, held) + std::floor(steps) * pixel();
        };
        at[0] = whole(right), at[1] = whole(up), at[2] = along(way, center) - ahead;
        for (unsigned c = 0; c < 3; ++c) {
            drawn.m[0][c] = right[c] / (2 * reach);
            drawn.m[1][c] = up[c] / (2 * reach);
            drawn.m[2][c] = way[c] / (2 * deep);
        }
        drawn.m[0][3] = .5f - at[0] / (2 * reach), drawn.m[1][3] = .5f - at[1] / (2 * reach), drawn.m[2][3] = .5f - at[2] / (2 * deep);
        // A little nearer to the sun than the surface that was drawn, or it would stand in its own light.
        look = drawn;
        look.m[2][3] -= std::max(2 * pixel(), least) / (2 * deep);
        for (unsigned a = 0; a < 2; ++a) look.m[a][3] -= device::lateShadows() / float(size);
        // The rim stays bright; a place is read a little beside itself, with the pixels around it.
        for (unsigned a = 0; a < 2; ++a) low[a] = 5.f / float(size), high[a] = 1 - low[a];
    }
    // How far a place has left the middle.
    float away(const float* p) const { return std::max(std::fabs(along(right, p) - at[0]), std::fabs(along(up, p) - at[1])); }
    static float along(const float* v, const float* p) { return v[0] * p[0] + v[1] * p[1] + v[2] * p[2]; }
};

// The windows of all maps, the finest first, in the coordinates of one mesh.
template <class Source> struct Windows {
    MapWindow window[4]; // render::Painter::kSunLevels
    Source source[4];
    unsigned count{};
    // The first that holds a box wholly; else the widest one, whose rim is in the light.
    unsigned whole(const float* center, const float* extent) const {
        for (unsigned n = 0; n < count; ++n)
            if (window[n].covers(center, extent) == 2) return n;
        return count ? count - 1 : 0;
    }
};

// How trees stood when they were first seen. Their shadows are drawn once in a while, each time a little further in the
// wind: they would jump.
class RestingPoses {
public:
    void forget() { known_.clear(), matrices_.clear(), std::fill(std::begin(slot_), std::end(slot_), 0); }
    const Matrix* of(const void* model, const Matrix* now, unsigned count) {
        std::uint32_t key = std::uint32_t(reinterpret_cast<std::uintptr_t>(model));
        const float root[3]{now->m[0][3], now->m[1][3], now->m[2][3]};
        std::uint32_t word[3];
        std::memcpy(word, root, sizeof word);
        for (std::uint32_t w : word) key = (key ^ w) * 16777619u;
        unsigned at = (key ^ key >> 15) % kSlots;
        for (; slot_[at]; at = (at + 1) % kSlots) {
            const Known& k = known_[slot_[at] - 1];
            if (k.model == model && k.count == count && !std::memcmp(k.root, root, sizeof root)) return &matrices_[k.at];
        }
        if (known_.size() >= kSlots / 2 || matrices_.size() + count > kMatrices) return now;
        if (!matrices_.capacity()) matrices_.reserve(kMatrices), known_.reserve(kSlots / 2);
        known_.push_back({model, {root[0], root[1], root[2]}, count, unsigned(matrices_.size())});
        matrices_.insert(matrices_.end(), now, now + count);
        slot_[at] = std::uint16_t(known_.size());
        return &matrices_[known_.back().at];
    }
private:
    static constexpr unsigned kSlots = 1024, kMatrices = 3072;
    struct Known { const void* model; float root[3]; unsigned count, at; };
    std::vector<Known, device::Linear<Known>> known_;
    std::vector<Matrix, device::Linear<Matrix>> matrices_;
    std::uint16_t slot_[kSlots]{};
};

} // namespace render::shadow

#endif // WW_RENDER_SUN_MAP_HPP
