// Generated geometry only. No GPU or game resources required.
#include "citrogx/n64_rect.hpp"
#include <cmath>
#include <cstdio>

namespace {
using namespace citrogx;
using namespace citrogx::n64::rect;

constexpr bool fills() {
    N64Vertex v[4]{};
    constexpr Box pixel{8, 12, 8, 12};
    if (!fill(v, pixel, 0x12345678) || v[2].x != 12 || v[2].y != 16 || v[0].z != 1 ||
        v[1].color[0] != 0x12 || v[3].color[3] != 0x78) {
        return false;
    }
    if (fill(v, pixel, 0, false) || fill(v, {0, 0, 32767, 8}, 0) || !depth(v, pixel)) {
        return false;
    }
    constexpr auto writes = native::kWriteColor | native::kWriteAlpha | native::kWriteDepth;
    return v[1].z == 0 && (depthPixel().depth & writes) == native::kWriteDepth;
}

constexpr bool textures() {
    native::Image image{};
    image.widthLog2 = 5;
    image.heightLog2 = 4;
    N64Vertex v[4]{};
    N64Material m{};
    if (!texture(v, {-1, 1, 15, 9}, {32, 64, -1024, 512, true}, m, image) || v[0].x != -1 ||
        v[1].s != 32 || v[1].t != 128 || v[3].s != -32 || v[3].t != 64 || m.uv[2] != 0.5f / 32 ||
        m.uv[3] != 1 - 0.5f / 16) {
        return false;
    }
    if (!texture(v, {0, 0, 12, 4}, {0, 0, 4096, 1024, false, true}, m, image) || v[2].x != 16 ||
        v[2].y != 8 || v[2].s != 128 || v[2].t != 64 || !(m.flags & N64_POINTS) || m.uv[2] != 0 ||
        m.uv[3] != 1) {
        return false;
    }
    image.widthLog2 = 10;
    if (!texture(v, {0, 0, 4096, 4}, {0, 0}, m, image) || v[1].s * m.uv[0] + m.uv[2] != 1) {
        return false;
    }
    image.heightLog2 = 11;
    return !texture(v, {0, 0, 4, 4}, {0, 0}, m, image);
}

static_assert(fills());
static_assert(textures());
static_assert(n64::rect::Screen{320, 240}.scissor({-8, 0, 8, 8}).width == 2);
static_assert(n64::rect::Screen{}.scissor({1280, 0, 1500, 240}).width == 0);
static_assert(n64::rect::Screen{400, 240, {-160, 0, 1440, 960}}.scissor({0, 0, 1280, 960}).x == 40);
} // namespace

int main() {
    constexpr n64::rect::Screen screen{};
    for (int x = 0; x <= 1280; ++x) {
        const auto edge = std::int16_t(x);
        const auto left = screen.scissor({0, 0, edge, 960});
        const auto right = screen.scissor({edge, 0, 1280, 960});
        if (left.width != right.x || left.width + right.width != screen.width) {
            std::fprintf(stderr, "Gap or overlap at quarter pixel %d\n", x);
            return 1;
        }
    }
    auto p = screen.canvas();
    screen.viewport({-320, 0, 320, 480}, p.m);
    if (std::abs(p.m[0][3] + 1.5f) > 1e-6f || p.m[1][3] != 1 ||
        std::abs(1280 * p.m[0][0] - 1) > 1e-6f || p.m[2][2] != -0.5f || p.m[3][3] != 1) {
        std::fputs("Off-screen projection changed depth or lost its origin\n", stderr);
        return 1;
    }
}
