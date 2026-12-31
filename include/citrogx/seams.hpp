// Two shapes of one model that meet have the same corners, but each shape counts them from its own origin. The
// vertex program rounds the two sums in two ways, and the rasterizer then puts corners on sixteenths of a pixel.
// Here and there the middle of a pixel lies in neither shape, and one pixel of the background shows for one picture.
// Call close() once for each rigid shape, in a converter or while a model loads. It moves the open edges outwards in
// their own plane by a small part of a unit, so that neighbours lie over each other. This removes almost all of
// these pixels. A few can stay where a sixteenth of a pixel is larger than the distance (see kLeast and kMost).
//
// The records of CitroGX::CitroGX and CitroGX::HD have the same members, so both can use this header.
// Do not use it for translucent shapes: a line shows where two of them lie over each other.
#ifndef CITROGX_SEAMS_HPP
#define CITROGX_SEAMS_HPP

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>

namespace citrogx::seams {

struct Vector {
    float x, y, z;
};
constexpr Vector operator-(Vector a, Vector b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
constexpr Vector operator+(Vector a, Vector b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
constexpr Vector operator*(Vector a, float f) { return {a.x * f, a.y * f, a.z * f}; }
constexpr float dot(Vector a, Vector b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

// The distance is this part of half the size of a shape, between two limits in units of the model.
constexpr float kPart = 1 / 3000.f, kLeast = .06f, kMost = .5f;
constexpr float kAside = .1f; // A corner can leave the plane of a triangle by this part of the distance.

// True for a rigid shape with one group of triangles, whose vertices the game does not bend.
template <class Shape> bool concerns(const Shape& s) {
    constexpr unsigned skin = 2; // ShapeSkin in both formats.
    return !(s.flags & skin) && s.groupCount == 1 && !s.matrixKind && !s.sources && s.indexCount >= 3 &&
           s.indexCount % 3 == 0 && s.vertexCount && s.vertexCount < 65535 && s.stride >= sizeof(Vector);
}

// How far the open edges of a shape go out.
template <class Shape> float reach(const Shape& s) {
    return std::clamp(std::max({s.extent[0], s.extent[1], s.extent[2]}) * kPart, kLeast, kMost);
}

// First a link in the list of the lower corner. Later two separate lists share the memory.
struct Edge {
    std::uint32_t next, other;
};
template <class Shape> unsigned slotsFor(const Shape& s) {
    unsigned slots = 16;
    while (slots < 2 * s.vertexCount) {
        slots *= 2;
    }
    return slots;
}
// Bytes of scratch memory for close(), aligned to four bytes. Allocate the largest result once for a model.
template <class Shape> std::size_t roomFor(const Shape& s) {
    return s.indexCount * sizeof(Edge) +
           s.vertexCount * (2 * sizeof(Vector) + 2 * sizeof(std::uint32_t) + sizeof(std::uint16_t)) +
           slotsFor(s) * sizeof(std::uint16_t) + 8;
}

// `base` is the address that the offsets of the shape start from. The indices have 16 bits.
// Returns false and changes nothing if the shape does not qualify or an index is out of range.
// Positions change, and no other byte of a vertex. Flush the cache, or tell the engine that the memory changed.
template <class Shape> bool close(void* base, const Shape& s, void* memory) {
    if (!concerns(s)) {
        return false;
    }
    constexpr std::uint32_t kTwice = 1u << 31;
    auto* const vertex = static_cast<std::uint8_t*>(base) + s.vertices;
    const auto* const index = reinterpret_cast<const std::uint16_t*>(static_cast<std::uint8_t*>(base) + s.indices);
    const unsigned corners = s.vertexCount, indices = s.indexCount, slots = slotsFor(s);
    auto* const edge = static_cast<Edge*>(memory);
    auto* const place = reinterpret_cast<Vector*>(edge + indices);
    auto* const out = place + corners;
    auto* const first = reinterpret_cast<std::uint32_t*>(out + corners); // The edges of a corner, plus 1.
    auto* const ways = first + corners;
    auto* const same = reinterpret_cast<std::uint16_t*>(ways + corners); // The first vertex in the same place.
    auto* const slot = same + corners;                                   // A vertex plus 1, by its place.
    std::memset(out, 0, corners * (sizeof(Vector) + 2 * sizeof(std::uint32_t)));
    std::memset(slot, 0, slots * sizeof *slot);
    for (unsigned v = 0; v < corners; ++v) {
        std::memcpy(place + v, vertex + v * s.stride, sizeof(Vector));
        place[v] = place[v] + Vector{0, 0, 0}; // -0 and 0 are one place.
        std::uint32_t bits[3];
        std::memcpy(bits, place + v, sizeof bits);
        unsigned n = ((bits[0] * 0x9E3779B1u ^ bits[1]) * 0x85EBCA77u ^ bits[2]) * 0xC2B2AE3Du >> 7 & (slots - 1);
        while (slot[n] && std::memcmp(place + slot[n] - 1, bits, sizeof bits)) {
            n = (n + 1) & (slots - 1);
        }
        if (!slot[n]) {
            slot[n] = std::uint16_t(v + 1);
        }
        same[v] = std::uint16_t(slot[n] - 1);
    }
    const auto next = [](unsigned i) { return i % 3 == 2 ? i - 2 : i + 1; };
    for (unsigned i = 0; i < indices; i += 3) {
        if (index[i] >= corners || index[i + 1] >= corners || index[i + 2] >= corners) {
            return false;
        }
        const unsigned c[3]{same[index[i]], same[index[i + 1]], same[index[i + 2]]};
        for (unsigned k = 0; k < 3; ++k) {
            unsigned a = c[k], b = c[k == 2 ? 0 : k + 1];
            if (a > b) {
                std::swap(a, b);
            }
            edge[i + k] = {first[a], a == b ? b | kTwice : b};
            if (a == b) {
                continue;
            }
            unsigned n = first[a];
            while (n && (edge[n - 1].other & ~kTwice) != b) {
                n = edge[n - 1].next;
            }
            if (n) {
                edge[n - 1].other |= kTwice;
                edge[i + k].other = b | kTwice;
            } else {
                first[a] = i + k + 1;
            }
        }
    }
    // Edge::next now holds the open edges. For each, find the direction out of the shape.
    unsigned opens = 0;
    for (unsigned i = 0; i < indices; ++i) {
        if (!(edge[i].other & kTwice)) {
            edge[opens++].next = i;
        }
    }
    if (!opens) {
        return true;
    }
    const auto open = [&](auto&& tell) {
        for (unsigned n = 0; n < opens; ++n) {
            const unsigned i = edge[n].next, a = same[index[i]], b = same[index[next(i)]],
                           c = same[index[next(next(i))]];
            const Vector p = place[a], along = place[b] - p, in = place[c] - p;
            const float length = dot(along, along);
            if (length < 1e-6f) {
                continue;
            }
            const Vector away = along * (dot(in, along) / length) - in; // From the third corner.
            const float size = dot(away, away);
            if (size > 1e-6f) {
                tell(a, b, away * (1 / std::sqrt(size)));
            }
        }
    };
    open([&](unsigned a, unsigned b, Vector way) {
        for (const unsigned c : {a, b}) {
            out[c] = out[c] + way;
            ++ways[c];
        }
    });
    const float far = reach(s);
    for (unsigned v = 0; v < corners; ++v) {
        if (!ways[v]) {
            continue;
        }
        const Vector middle = out[v] * (1.f / float(ways[v])); // The same distance across each of two edges.
        const float size = dot(middle, middle);
        if (size < .01f) {
            ways[v] = 0; // The directions cancel. There is no outside.
        } else {
            out[v] = middle * (far * std::min(1 / size, 2 / std::sqrt(size)));
        }
    }
    // Keep a corner in the plane of all its triangles. If not, a shape seen from its side comes away from its
    // neighbour. At the end of a fold only the direction along the fold stays. Where three planes meet, nothing stays.
    unsigned faces = 0; // In Edge::other.
    for (unsigned i = 0; i < indices; i += 3) {
        if (ways[same[index[i]]] | ways[same[index[i + 1]]] | ways[same[index[i + 2]]]) {
            edge[faces++].other = i;
        }
    }
    const auto each = [&](auto&& tell) {
        for (unsigned n = 0; n < faces; ++n) {
            const unsigned i = edge[n].other, c[3]{same[index[i]], same[index[i + 1]], same[index[i + 2]]};
            const Vector p = place[c[0]], q = place[c[1]] - p, r = place[c[2]] - p;
            const Vector normal{q.y * r.z - q.z * r.y, q.z * r.x - q.x * r.z, q.x * r.y - q.y * r.x};
            const float size = dot(normal, normal);
            if (size <= 1e-6f) {
                continue;
            }
            for (const unsigned k : c) {
                if (ways[k]) {
                    tell(k, normal, dot(out[k], normal), size);
                }
            }
        }
    };
    const float flat = .0001f * far * far, aside = kAside * kAside * far * far;
    for (unsigned sweep = 0; sweep < 3; ++sweep) {
        each([&](unsigned c, Vector normal, float off, float size) {
            if (off * off > flat * size) {
                out[c] = out[c] - normal * (off / size);
            }
        });
    }
    each([&](unsigned c, Vector, float off, float size) {
        if (off * off > aside * size) {
            ways[c] = 0;
        }
    });
    // Where many edges meet, a direction out of most of them can point into one. Such a corner stays.
    open([&](unsigned a, unsigned b, Vector way) {
        for (const unsigned c : {a, b}) {
            if (dot(out[c], way) < 0) {
                ways[c] = 0;
            }
        }
    });
    for (unsigned v = 0; v < corners; ++v) {
        if (ways[same[v]]) {
            const Vector p = place[v] + out[same[v]];
            std::memcpy(vertex + v * s.stride, &p, sizeof p);
        }
    }
    return true;
}

// Grow the boxes that the engine uses to skip a shape and its clusters, so that a moved edge stays inside them.
// Call this once after close(). `cluster` points to the first cluster of this shape, or is null if it has none.
template <class Shape, class Cluster> void grow(Shape& s, Cluster* cluster) {
    const float far = 2 * reach(s);
    for (unsigned c = 0; cluster && c < s.clusterCount; ++c) {
        for (float& e : cluster[c].extent) {
            e += far;
        }
    }
    for (float& e : s.extent) {
        e += far;
    }
}

} // namespace citrogx::seams

#endif
