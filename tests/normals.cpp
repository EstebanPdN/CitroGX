#include <citrogx/normals.hpp>

#include <array>
#include <cstdio>
#include <limits>

namespace {
namespace gx = citrogx;
using namespace gx::normals;

#define CHECK(condition)                                                                               \
    do {                                                                                               \
        if (!(condition)) {                                                                            \
            std::fprintf(stderr, "%s:%d: %s failed\n", __func__, __LINE__, #condition);                \
            return false;                                                                              \
        }                                                                                              \
    } while (false)

struct Vertex {
    Vector position;
    std::int16_t normal[3];
    std::uint16_t row;
    std::uint32_t color;
};
static_assert(sizeof(Vertex) == 24);
constexpr std::uint16_t triangle[]{0, 1, 2};
constexpr auto infinity = std::numeric_limits<float>::infinity();
constexpr auto nanValue = std::numeric_limits<float>::quiet_NaN();
constexpr auto one = int(gx::native::kNormalOne);

template<std::size_t N>
auto bytes(Vertex (&vertices)[N]) {
    return std::as_writable_bytes(std::span(vertices));
}

bool areaAndWinding() {
    Vertex vertices[]{{{0, 0, 0}, {}, 0, 0x11223344}, {{0, 1, 0}, {}, 0, 1},
                      {{1, 0, 0}, {}, 0, 2}, {{0, 0, 2}, {}, 0, 3}};
    // Two faces have twice as much area along X as along Z.
    constexpr std::uint16_t faces[]{0, 1, 2, 0, 3, 1, 0, 1, 1};
    Scratch scratch[4];
    CHECK(generate(bytes(vertices), sizeof(Vertex), faces, scratch));
    CHECK(vertices[0].color == 0x11223344 && vertices[0].row == 0);
    CHECK(vertices[0].normal[0] == int(2 * one / std::sqrt(5.f)));
    CHECK(vertices[0].normal[1] == 0 && vertices[0].normal[2] == int(one / std::sqrt(5.f)));
    CHECK(vertices[2].normal[2] == one && vertices[3].normal[0] == one);
    CHECK(generate(bytes(vertices), sizeof(Vertex), faces, scratch, {}, Winding::Counterclockwise));
    CHECK(vertices[2].normal[2] == -one && vertices[3].normal[0] == -one);
    return true;
}

bool sharedSpace() {
    Vertex vertices[]{{{0, 0, 0}, {}, 0, 0}, {{0, .001f, 0}, {}, 0, 1},
                      {{.0005f, 0, -.000125f}, {}, 3, 0xaabbccdd}};
    constexpr gx::Matrix palette[]{
        {{{1, 0, 0, 300000}, {0, 1, 0, -300000}, {0, 0, 1, 300000}}},
        {{{2, 0, 0, 300000}, {0, 3, 0, -300000}, {1, 0, 4, 300000}}}};
    Scratch scratch[3];
    CHECK(generate(bytes(vertices), sizeof(Vertex), triangle, scratch, palette));
    CHECK(vertices[0].normal[2] == one && vertices[1].normal[2] == one);
    const auto& v = vertices[2];
    CHECK(v.row == 3 && v.color == 0xaabbccdd && v.position.x == .0005f);
    CHECK(v.normal[0] == int(one / std::sqrt(17.f)) && v.normal[1] == 0);
    CHECK(v.normal[2] == int(4 * one / std::sqrt(17.f)));
    return true;
}

bool failureIsAtomic() {
    Vertex vertices[]{{{0, 0, 0}, {1, 2, 3}, 0, 7}, {{0, 1, 0}, {}, 0, 8}, {{1, 0, 0}, {}, 0, 9}};
    Scratch scratch[3];
    gx::Matrix matrix[]{{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}}}};
    const auto reject = [&](std::span<const std::uint16_t> idx, std::size_t stride = sizeof(Vertex)) {
        std::byte saved[sizeof vertices];
        std::memcpy(saved, vertices, sizeof saved);
        return !generate(bytes(vertices), stride, idx, scratch, matrix) &&
               std::memcmp(saved, vertices, sizeof saved) == 0;
    };
    constexpr std::uint16_t badIndex[]{0, 1, 2, 0, 1, 3};
    constexpr std::uint16_t unused[]{0, 1, 1};
    constexpr std::uint16_t cancelled[]{0, 1, 2, 0, 2, 1};
    CHECK(reject(badIndex) && reject(unused) && reject(cancelled));
    CHECK(reject({}) && reject({triangle, 2}) && reject(triangle, 0) && reject(triangle, 16));
    CHECK(!generate(bytes(vertices).first(71), sizeof(Vertex), triangle, scratch));
    CHECK(!generate(bytes(vertices), sizeof(Vertex), triangle, std::span(scratch).first(2)));
    CHECK(!generate(std::as_writable_bytes(std::span(scratch)), sizeof(Vertex), triangle, scratch));
    CHECK(!generate(bytes(vertices), sizeof(Vertex), triangle, scratch, {}, Winding(42)));
    std::array<gx::Matrix, gx::native::kGroupMatrices + 1> tooMany{};
    CHECK(!generate(bytes(vertices), sizeof(Vertex), triangle, scratch, tooMany));
    vertices[2].row = 1;
    CHECK(reject(triangle));
    vertices[2].row = 3;
    CHECK(reject(triangle) && !generate(bytes(vertices), sizeof(Vertex), triangle, scratch));
    vertices[2].row = 0;
    matrix[0].m[0][0] = 0;
    CHECK(reject(triangle));
    matrix[0].m[0][0] = infinity;
    CHECK(reject(triangle));
    matrix[0].m[0][0] = 1;
    vertices[2].position.x = nanValue;
    CHECK(reject(triangle));
    vertices[2].position.x = std::numeric_limits<float>::max();
    CHECK(reject(triangle));
    return true;
}

bool lightDirection() {
    gx::Light sun{};
    constexpr Vector origin{300000, 50, -300000};
    constexpr Vector ray{0, -4, 3};
    constexpr Vector rgb{.7f, .8f, .9f};
    CHECK(directionalLight(sun, ray, origin, rgb, 1000000));
    CHECK(sun.place[0] == 300000 && sun.place[1] == 800050 && sun.place[2] == -900000);
    CHECK(sun.fall == 0 && sun.color[0] == rgb.x && sun.color[1] == rgb.y &&
          sun.color[2] == rgb.z && sun.color[3] == 0);
    const auto saved = sun;
    CHECK(!directionalLight(sun, {}, origin, rgb, 1));
    CHECK(!directionalLight(sun, {nanValue, 0, 0}, origin, rgb, 1));
    CHECK(!directionalLight(sun, ray, {0, infinity, 0}, rgb, 1));
    CHECK(!directionalLight(sun, ray, origin, {0, -1, 0}, 1));
    for (auto distance : {0.f, -1.f, 1e18f, infinity, nanValue})
        CHECK(!directionalLight(sun, ray, origin, rgb, distance));
    CHECK(std::memcmp(&sun, &saved, sizeof sun) == 0);
    return true;
}
} // namespace

int main() {
    if (!areaAndWinding() || !sharedSpace() || !failureIsAtomic() || !lightDirection()) return 1;
    std::puts("Normals and directional light passed");
    return 0;
}
