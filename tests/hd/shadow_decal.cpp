#include "render/decal.hpp"
#include <cassert>
#include <cmath>
#include <initializer_list>

namespace render {
Current current{};
static MovingVertex buffer[12];
static unsigned used, batches;

void* vertexBytes(std::size_t bytes) {
    const unsigned count = bytes / sizeof(MovingVertex);
    assert(used + count <= 12);
    used += count;
    return buffer + used - count;
}

void batch(const Surface*, const Pose*, Primitive primitive, std::uint16_t flags, unsigned stride,
           const void* vertices, unsigned count) {
    assert(primitive == Primitive::Triangles && flags == MovingVertex::kFlags);
    assert(stride == sizeof(MovingVertex) && count == 3);
    assert(vertices == buffer + used / 2 * batches);
    ++batches;
}
void batch(const Surface* surface, const Pose* pose, Primitive primitive, std::uint16_t flags, unsigned stride,
           const void* vertices, unsigned count, const Behind&) {
    batch(surface, pose, primitive, flags, stride, vertices, count);
}
}

const render::Surface plain{};

int main() {
    using namespace render;
    // A flight rising 3 units per 4 horizontal. The eye crosses the old
    // 12 + 1 cutoff while staying on the visible side of the collision.
    constexpr float normal[]{-.6f, .8f, 0.f}, still[3]{};
    constexpr std::uint8_t color[]{12, 20, 30, 48};
    for (float origin : {0.f, 200000.f}) {
        current.origin[0] = current.origin[2] = origin;
        const decal::Corner corners[]{{origin,0,origin,0,0}, {origin+40,30,origin,1,0},
                                      {origin,0,origin+40,0,1}};
        for (float height : {-2.f, 0.f, .5f, 6.f, 12.f, 12.99f, 13.f, 13.01f, 40.f, 200.f}) {
            current.eyePlace[0] = origin;
            current.eyePlace[1] = height / .8f;
            current.eyePlace[2] = origin + 240;
            for (float offset : {0.f, -.5f, .5f}) {
                used = batches = 0;
                decal::Pieces pieces(1, {0, offset, 0});
                pieces.add(corners, 3, normal, 12, 280, still, 192, color);
                pieces.mark(&plain);
                pieces.paint(&plain);
                if (height < 1) {
                    assert(pieces.empty() && !batches);
                    continue;
                }
                assert(!pieces.empty() && batches == 2);
                const auto elevation = [](const MovingVertex& v) { return -.6f*v.x + .8f*v.y; };
                for (unsigned i = 0; i < 3; ++i) {
                    const auto& a = buffer[i];
                    const auto& b = buffer[i+3];
                    assert(a.color[3] == 192 && b.color[3] == 48);
                    assert(std::isfinite(a.z) && std::isfinite(b.z));
                    assert(elevation(a) > 0 && elevation(a) <= height - .999f);
                    assert(std::fabs(elevation(a) - std::fmin(12.f, height - 1)) < .001f);
                    assert(std::fabs(elevation(b) + 280) < .001f);
                    assert(a.z < 240 && b.z < a.z);
                    assert(a.s == corners[i].s && a.t == corners[i].t);
                }
            }
        }
    }

    // A displaced sample on a nearly edge-on receiver must not submit a
    // partial fan or consume room if the last corner crosses the eye.
    current = {};
    current.eyePlace[1] = 2;
    used = batches = 0;
    const decal::Corner quad[]{{0,0,0,0,0}, {4,0,0,1,0}, {4,0,4,1,1}, {0,1,4,0,1}};
    decal::Pieces pieces(2, {0,1,0});
    pieces.add(quad, 4, {0,1,0}, 12, 280, still, 192, color);
    assert(pieces.empty());
    pieces.add(quad, 3, {0,1,0}, 12, 280, still, 192, color);
    pieces.mark(&plain);
    pieces.paint(&plain);
    assert(batches == 2);
}
