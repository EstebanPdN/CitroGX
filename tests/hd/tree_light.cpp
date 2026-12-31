// c++ -std=c++20 -ISource/port/include -ISource/render/include ...
#include "render/tree_light.hpp"
#include <cassert>
#include <cstddef>
#include <limits>

namespace {
struct Vertex {
    float xyz[3];
    std::int16_t normal[3];
    std::uint16_t row;
    std::uint32_t color;
};
struct Fixture {
    native::Model model{};
    native::Group group{0, 3, 0, 2};
    std::uint16_t table[2]{1, 0};
    Vertex vertices[3]{{{0, 0, 0}, {}, 0, 1}, {{0, 1, 0}, {}, 0, 2},
                       {{.5f, 0, -.125f}, {}, 3, 0x11223344}};
    std::uint16_t indices[3]{0, 1, 2};
    native::Shape shape{};
    Fixture() {
        model.size = sizeof(Fixture);
        model.groups = offsetof(Fixture, group);
        model.matrixTable = offsetof(Fixture, table);
        shape.flags = native::ShapeColor | native::ShapeSkin;
        shape.stride = sizeof(Vertex);
        shape.vertexCount = shape.indexCount = 3;
        shape.vertices = offsetof(Fixture, vertices);
        shape.indices = offsetof(Fixture, indices);
        shape.groupCount = 1;
    }
};
}

int main() {
    constexpr render::Matrix joints[]{
        {{{2, 0, 0, 300000}, {0, 3, 0, -300000}, {1, 0, 4, 300000}}},
        {{{1, 0, 0, 300000}, {0, 1, 0, -300000}, {0, 0, 1, 300000}}}};
    render::Pose pose{};
    pose.now = joints;
    pose.count = 2;
    Fixture palm;
    assert(plants::treeNormals(palm.model, palm.shape, &pose));
    assert(palm.shape.flags & native::ShapeNormal);
    assert(palm.vertices[0].normal[2] == native::kNormalOne);
    const auto& v = palm.vertices[2];
    assert(v.row == 3 && v.color == 0x11223344);
    assert(v.normal[0] == int(native::kNormalOne / std::sqrt(17.f)));
    assert(v.normal[2] == int(4 * native::kNormalOne / std::sqrt(17.f)));
    assert(!plants::treeNormals(palm.model, palm.shape, &pose));
    Fixture copies;
    assert(plants::treeNormals(copies.model, copies.shape, nullptr));
    assert(copies.vertices[2].row == 3);
    Fixture bad;
    bad.indices[2] = 3;
    assert(!plants::treeNormals(bad.model, bad.shape, &pose));
    bad.indices[2] = 2;
    bad.vertices[2].row = 1;
    assert(!plants::treeNormals(bad.model, bad.shape, &pose));
    bad.vertices[2].row = 3;
    bad.vertices[2].xyz[0] = std::numeric_limits<float>::infinity();
    assert(!plants::treeNormals(bad.model, bad.shape, &pose));
    assert(!(bad.shape.flags & native::ShapeNormal) && bad.vertices[0].normal[2] == 0);

    render::Surface s{};
    s.channel[0] = s.channel[1] = native::ChannelVertexMaterial;
    s.colors.ambient[3] = 77;
    render::Light sun{};
    constexpr float origin[]{300000, 0, -300000}, way[]{0, -.8f, .6f};
    plants::treeSun(s, sun, way, origin);
    assert(s.light[0] == &sun && sun.place[0] == origin[0] && sun.place[2] < origin[2]);
    assert(s.channel[0] == (native::ChannelLit | native::ChannelLight0 | native::ChannelVertexMaterial));
    assert(s.channel[1] == native::ChannelVertexMaterial && s.colors.ambient[3] == 77);
    for (int i = 0; i < 3; ++i) {
        assert(std::fabs((origin[i] - sun.place[i]) / 2097152.f - way[i]) < 1e-6f);
        assert(s.colors.ambient[i] < 255 && s.colors.ambient[i] / 255.f + sun.color[i] >= 1.f);
    }
}
