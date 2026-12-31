// Build an indexed collision mesh on the host from Converter::geometry.
// Pass std::ref(mesh) to retain the output across calls to different roots.
#ifndef CITROGX_TOOLS_N64_GEOMETRY_HPP
#define CITROGX_TOOLS_N64_GEOMETRY_HPP

#include "fast3d.hpp"

#include <array>
#include <compare>
#include <limits>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

namespace fast3d {

class CollisionGeometry {
public:
    // Position and source flags determine a collision point. A texture seam or
    // a change of vertex color does not split it.
    struct Vertex {
        std::array<s16, 3> place;
        u16 flags;
        auto operator<=>(const Vertex&) const = default;
    };

    struct Surface {
        s16 type{};
        u16 section{};
        u16 clip{};
        bool operator==(const Surface&) const = default;
    };

    struct Triangle {
        std::array<u32, 3> indices;
        Surface surface;
    };

    // Set these before each root. The caller owns the meaning of the surface
    // fields and decides which roots need reversed winding for a mirrored map.
    Surface surface{};
    bool reverseWinding{};

    void operator()(const SourceVertex& a, const SourceVertex& b, const SourceVertex& c) {
        Triangle triangle{{index(a), index(b), index(c)}, surface};
        if (reverseWinding) {
            std::swap(triangle.indices[1], triangle.indices[2]);
        }
        // Keep repeated and degenerate faces. A game's physics filters may
        // depend on their order or assign a different surface to a second use.
        triangles_.push_back(triangle);
    }

    const std::vector<Vertex>& vertices() const { return vertices_; }
    const std::vector<Triangle>& triangles() const { return triangles_; }

private:
    u32 index(const SourceVertex& source) {
        const Vertex key{{source.place[0], source.place[1], source.place[2]}, source.flags};
        const auto found = indices_.lower_bound(key);
        if (found != indices_.end() && found->first == key) {
            return found->second;
        }
        if (vertices_.size() > std::numeric_limits<u32>::max()) {
            throw std::length_error("collision vertex index exceeds 32 bits");
        }
        const auto number = static_cast<u32>(vertices_.size());
        vertices_.push_back(key);
        indices_.emplace_hint(found, key, number);
        return number;
    }

    std::map<Vertex, u32> indices_;
    std::vector<Vertex> vertices_;
    std::vector<Triangle> triangles_;
};

} // namespace fast3d

#endif // CITROGX_TOOLS_N64_GEOMETRY_HPP
