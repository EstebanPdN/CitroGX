// The painted trees have a matrix number in the fourth short of each
// normal, but no direction. Build that direction once, in a common pose.
#pragma once

#include "render/render.hpp"
#include "render/room_normals.hpp"
#include <cstdlib>

namespace plants {

inline bool treeNormals(native::Model& model, native::Shape& shape, const render::Pose* pose) {
    using namespace render::room;
    if (!(shape.flags & native::ShapeSkin) || !(shape.flags & native::ShapeColor) ||
        shape.flags & (native::ShapeNormal | native::ShapeMovement) ||
        !shape.vertexCount || shape.vertexCount > 65535 || !shape.indexCount ||
        shape.indexCount % 3 || shape.groupCount != 1 || shape.stride < 24) return false;
    auto* base = reinterpret_cast<std::uint8_t*>(&model);
    const auto& group = reinterpret_cast<const native::Group*>(base + model.groups)[shape.firstGroup];
    const auto* table = reinterpret_cast<const std::uint16_t*>(base + model.matrixTable) + group.firstMatrix;
    const auto vertex = [&](unsigned i) { return base + shape.vertices + i * shape.stride; };
    struct Point { Vector p, sum; const render::Matrix* joint; };
    struct Storage { Point* data; ~Storage() { std::free(data); } };
    Storage storage{static_cast<Point*>(std::calloc(shape.vertexCount, sizeof(Point)))};
    auto* points = storage.data;
    if (!points) return false;
    for (unsigned i = 0; i < shape.vertexCount; ++i) {
        Vector p;
        std::memcpy(&p, vertex(i), sizeof p);
        // Repeated trees have independent triangles per copy, all in the
        // same local space. A palm can span multiple joints in one face.
        if (!pose) { points[i].p = p; continue; }
        std::uint16_t row;
        std::memcpy(&row, vertex(i) + 18, sizeof row);
        if (row % 3 || row / 3 >= group.matrixCount || table[row / 3] >= pose->count) return false;
        const auto& joint = pose->now[table[row / 3]];
        points[i].joint = &joint;
        const auto at = [&](int k) {
            const auto& m = joint.m[k];
            return m[0]*p.x + m[1]*p.y + m[2]*p.z + (m[3] - pose->now[0].m[k][3]);
        };
        points[i].p = {at(0), at(1), at(2)};
    }
    const auto sub = [](Vector p, Vector q) { return Vector{p.x-q.x, p.y-q.y, p.z-q.z}; };
    for (unsigned i = 0; i < shape.indexCount; i += 3) {
        std::uint16_t index[3];
        std::memcpy(index, base + shape.indices + 2*i, sizeof index);
        for (auto v : index) if (v >= shape.vertexCount) return false;
        const Vector p = points[index[0]].p;
        const Vector a = sub(points[index[2]].p, p), b = sub(points[index[1]].p, p);
        const Vector n{a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
        for (auto v : index) {
            Vector& sum = points[v].sum;
            sum.x += n.x;
            sum.y += n.y;
            sum.z += n.z;
        }
    }
    for (unsigned i = 0; i < shape.vertexCount; ++i) {
        Vector n = points[i].sum;
        if (points[i].joint) {
            // Undo the shader's inverse transpose. Later poses can move
            // the fronds without changing their light relative to the sun.
            const auto& m = points[i].joint->m;
            const auto local = [&](int k) { return m[0][k]*n.x + m[1][k]*n.y + m[2][k]*n.z; };
            n = {local(0), local(1), local(2)};
        }
        const float length2 = n.x*n.x + n.y*n.y + n.z*n.z;
        if (!std::isfinite(length2)) return false;
        if (!(length2 > 1e-16f)) n = {0, 1, 0};
        points[i].sum = n;
    }
    for (unsigned i = 0; i < shape.vertexCount; ++i) {
        const auto& n = points[i].sum;
        const float scale = float(native::kNormalOne) / std::sqrt(n.x*n.x + n.y*n.y + n.z*n.z);
        const std::int16_t xyz[]{std::int16_t(n.x * scale), std::int16_t(n.y * scale), std::int16_t(n.z * scale)};
        std::memcpy(vertex(i) + 12, xyz, sizeof xyz);
    }
    shape.flags |= native::ShapeNormal;
    return true;
}

// Keep the painted shade endpoint and texture alpha. Only the RGB
// interpolation toward the sunlit colour changes with orientation.
inline void treeSun(render::Surface& s, render::Light& sun, const float (&way)[3], const float (&origin)[3]) {
    s.channel[0] |= native::ChannelLit | native::ChannelLight0;
    s.light[0] = &sun;
    for (unsigned c = 0; c < 3; ++c) {
        s.colors.ambient[c] = 0;     // The shadow colour is the light of the air already
        // The vertex program uses point lights. Across an island a light
        // this far away follows the shadow direction within half a degree.
        sun.place[c] = origin[c] - way[c] * 2097152.f;
        sun.color[c] = 1.15f;        // Between two colours, what light does between two lights
    }
    sun.color[3] = 0;
}
} // namespace plants
