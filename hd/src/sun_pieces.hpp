// The triangles of a mesh that lie across the edge of one of the sun's maps, cut along it: corners like those of the
// mesh's file, and triangles for each map. A village has hundreds of them in every picture. Nearly all cross one line only:
// those are cut here, and neighbours share their corners; Splitter does the others.
#ifndef WW_RENDER_SUN_PIECES_HPP
#define WW_RENDER_SUN_PIECES_HPP

#include "device.hpp"
#include "render/native_format.h"
#include "shadow_indices.hpp"
#include "shadow_split.hpp"

#include <cstdint>
#include <cstring>
#include <vector>

namespace render {

class Pieces {
public:
    static constexpr unsigned kMost = 2400;
    static constexpr unsigned kIndices = 3 * kMost; // Of all maps together
    static constexpr std::size_t kRoom = kMost * (48 + 8 + 6) + 1024; // Bytes, more than all of them need
    unsigned count{}, indices{};
    const std::uint8_t* normals{};   // Eight bytes for each corner, in a list of their own
    template <class T> using List = std::vector<T, device::Linear<T>>;
    List<std::uint8_t> vertices, normal;
    List<std::uint16_t> index[shadow::kSources];

    void clear(const native::Shape& s, const void* own, bool used) {
        if (count) for (auto& list : index) list.clear();
        count = indices = 0;
        flags_ = s.flags, stride_ = s.stride;
        normals = used ? static_cast<const std::uint8_t*>(own) : nullptr;
    }
    // The next triangles are of one cluster.
    void cluster(const shadow::MapWindow* window, unsigned from, unsigned most, const float* center, const float* extent) {
        lines.set(window, from, most, center, extent);
        for (Known& k : known_) k.index = kNone;
        for (Side& s : side_) s.line = 255;
    }
    // The bits of a corner (Lines).
    unsigned bits(const std::uint8_t* corners, unsigned vertices, unsigned at) {
        Known& k = known_[at % kKnown];
        if (k.index != at) learn(k, corners, vertices, at);
        return k.bits;
    }
    shadow::Lines lines;
    // Cuts a triangle along one line: what lies beyond it goes to `far`, the rest to `near`.
    template <class Source> bool halve(unsigned line, const unsigned (&bits)[3], Source near, Source far, const std::uint8_t* corners, const std::uint16_t* triangle) {
        if (count + 5 > kMost || indices + 9 > kIndices || stride_ > 48) return false;
        ready();
        const bool beyond[3]{bool(bits[0] >> line & 1), bool(bits[1] >> line & 1), bool(bits[2] >> line & 1)};
        const unsigned a = beyond[1] == beyond[2] ? 0 : beyond[0] == beyond[2] ? 1 : 2, b = (a + 1) % 3, c = (a + 2) % 3; // a: alone on its side
        const unsigned A = own(corners, triangle[a]), B = own(corners, triangle[b]), C = own(corners, triangle[c]);
        const unsigned M = side(line, corners, triangle[a], triangle[b]), N = side(line, corners, triangle[a], triangle[c]);
        const unsigned tip = unsigned(beyond[a] ? far : near), foot = unsigned(beyond[a] ? near : far);
        const auto put = [&](unsigned to, unsigned x, unsigned y, unsigned z) {
            auto& list = index[to];
            const auto at = list.size();
            list.resize(at + 3);
            list[at] = std::uint16_t(x), list[at + 1] = std::uint16_t(y), list[at + 2] = std::uint16_t(z);
        };
        put(tip, A, M, N);
        if (apart(M, C) <= apart(B, N)) put(foot, M, B, C), put(foot, M, C, N);
        else put(foot, M, B, N), put(foot, B, C, N);
        indices += 9;
        return true;
    }
    template <class Source> bool add(const shadow::Splitter& cut, const Source* source, const std::uint8_t* corners, const std::uint16_t* triangle) {
        unsigned more = 0;
        for (unsigned k = 0; k < cut.parts(); ++k) more += cut.part(k).count;
        if (count + more > kMost || indices + 3 * more > kIndices || stride_ > 48) return false;
        ready();
        indices += 3 * more;
        const std::uint8_t *in[3], *up[3]{};
        for (unsigned i = 0; i < 3; ++i) {
            in[i] = corners + triangle[i] * stride_;
            if (normals) up[i] = normals + triangle[i] * 8;
        }
        for (unsigned k = 0; k < cut.parts(); ++k) {
            const auto& part = cut.part(k);
            auto& list = index[unsigned(source[part.source])];
            for (unsigned i = 2; i < part.count; ++i)
                for (unsigned n : {0u, i - 1, i}) list.push_back(std::uint16_t(count + n));
            for (unsigned i = 0; i < part.count; ++i, ++count) corner(part.corner[i], in, up);
        }
        return true;
    }

private:
    static constexpr unsigned kKnown = 64, kSides = 32, kNone = 0xffff;
    static constexpr std::uint16_t kNew = 0xffff;
    // Corners of the cluster, by their number: they follow each other in the file, but for those that it shares
    struct Known { std::uint16_t index, bits, corner, none; } known_[kKnown];
    struct Side { std::uint16_t low, high, corner; std::uint8_t line; } side_[kSides]; // Points on its triangles' sides
    [[gnu::noinline]] void learn(Known& k, const std::uint8_t* corners, unsigned vertices, unsigned at) {
        float p[3]{};
        if (at < vertices) std::memcpy(p, corners + at * stride_, sizeof p);
        k = {std::uint16_t(at), std::uint16_t(lines.bits(p)), kNew, 0};
    }
    void ready() {
        if (!vertices.empty()) return;
        vertices.resize(kMost * 48), normal.resize(kMost * 8);
        for (auto& list : index) list.reserve(kIndices);
    }
    float apart(unsigned a, unsigned b) const {
        float p[3], q[3];
        std::memcpy(p, vertices.data() + a * stride_, sizeof p), std::memcpy(q, vertices.data() + b * stride_, sizeof q);
        const float x = p[0] - q[0], y = p[1] - q[1], z = p[2] - q[2];
        return x * x + y * y + z * z;
    }
    unsigned own(const std::uint8_t* corners, unsigned at) { // A corner of the file
        Known& k = known_[at % kKnown];
        const bool here = k.index == at;
        if (here && k.corner != kNew) return k.corner;
        std::memcpy(vertices.data() + count * stride_, corners + at * stride_, stride_);
        if (normals) std::memcpy(normal.data() + count * 8, normals + at * 8, 8);
        if (here) k.corner = std::uint16_t(count);
        return count++;
    }
    template <class T> static void blend(const std::uint8_t* a, const std::uint8_t* b, int part, unsigned n, std::uint8_t* out) {
        for (unsigned i = 0; i < n; ++i) {
            T v, w;
            std::memcpy(&v, a + i * sizeof v, sizeof v), std::memcpy(&w, b + i * sizeof w, sizeof w);
            v = T(int(v) + int((std::int64_t(int(w) - int(v)) * part + 32768) >> 16));
            std::memcpy(out + i * sizeof v, &v, sizeof v);
        }
    }
    unsigned side(unsigned line, const std::uint8_t* corners, unsigned from, unsigned to) {
        if (from > to) std::swap(from, to);
        Side& s = side_[(from * 5 + to + line * 11) % kSides];
        if (s.line == line && s.low == from && s.high == to) return s.corner;
        s = {std::uint16_t(from), std::uint16_t(to), std::uint16_t(count), std::uint8_t(line)};
        const std::uint8_t *a = corners + from * stride_, *b = corners + to * stride_;
        std::uint8_t* const out = vertices.data() + count * stride_;
        float p[3], q[3], at[3];
        std::memcpy(p, a, sizeof p), std::memcpy(q, b, sizeof q);
        const float t = lines.cross(line, p, q, at);
        const int part = int(t * 65536);
        std::memcpy(out, at, sizeof at);
        unsigned next = 12;
        const auto run = [&](bool there, bool wide, unsigned n, auto same) {
            if (!there) return;
            if (wide) {
                for (unsigned i = 0; i < n; ++i) {
                    float v, w;
                    std::memcpy(&v, a + next + 4 * i, 4), std::memcpy(&w, b + next + 4 * i, 4);
                    v += t * (w - v);
                    std::memcpy(out + next + 4 * i, &v, 4);
                }
            } else blend<decltype(same)>(a + next, b + next, part, n, out + next);
            next += n * (wide ? 4 : unsigned(sizeof same));
        };
        using namespace native;
        run(flags_ & (ShapeNormal | ShapeSkin | ShapeMovement), false, 4, std::int16_t{});
        run(flags_ & ShapeTexture0, flags_ & ShapeTexture0Float, 2, std::int16_t{});
        run(flags_ & ShapeTexture1, flags_ & ShapeTexture1Float, 2, std::int16_t{});
        run(flags_ & ShapeColor, false, 4, std::uint8_t{});
        if (normals) blend<std::int16_t>(normals + from * 8, normals + to * 8, part, 4, normal.data() + count * 8);
        return count++;
    }
    template <class T> static void mix(const std::uint8_t* const (&in)[3], const float* share, unsigned n, std::uint8_t* out) {
        for (unsigned i = 0; i < n; ++i) {
            float sum = 0;
            for (unsigned k = 0; k < 3; ++k) {
                T v;
                std::memcpy(&v, in[k] + i * sizeof v, sizeof v);
                sum += share[k] * float(v);
            }
            T v;
            if constexpr (std::is_floating_point_v<T>) v = sum;
            else v = T(std::lrintf(sum));
            std::memcpy(out + i * sizeof v, &v, sizeof v);
        }
    }
    void corner(const shadow::Corner& c, const std::uint8_t* const (&in)[3], const std::uint8_t* const (&up)[3]) {
        std::uint8_t* const out = vertices.data() + count * stride_;
        std::uint8_t* const turned = normal.data() + count * 8;
        for (unsigned k = 0; k < 3; ++k) {
            if (c.share[k] != 1) continue;
            std::memcpy(out, in[k], stride_);
            if (normals) std::memcpy(turned, up[k], 8);
            return;
        }
        std::memcpy(out, c.at, 12);
        unsigned at = 12;
        const auto part = [&](bool there, bool wide, unsigned n, auto same) {
            if (!there) return;
            const std::uint8_t* const from[3]{in[0] + at, in[1] + at, in[2] + at};
            if (wide) mix<float>(from, c.share, n, out + at);
            else mix<decltype(same)>(from, c.share, n, out + at);
            at += n * (wide ? 4 : unsigned(sizeof same));
        };
        using namespace native;
        part(flags_ & (ShapeNormal | ShapeSkin | ShapeMovement), false, 4, std::int16_t{});
        part(flags_ & ShapeTexture0, flags_ & ShapeTexture0Float, 2, std::int16_t{});
        part(flags_ & ShapeTexture1, flags_ & ShapeTexture1Float, 2, std::int16_t{});
        part(flags_ & ShapeColor, false, 4, std::uint8_t{});
        if (normals) mix<std::int16_t>(up, c.share, 4, turned);
    }
    std::uint32_t flags_{};
    unsigned stride_{};
};

} // namespace render

#endif // WW_RENDER_SUN_PIECES_HPP
