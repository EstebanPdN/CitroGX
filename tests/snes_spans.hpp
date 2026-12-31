// Shared regression cases for the ARM and desktop builds. All inputs are synthetic.
#pragma once

#include <citrogx/snes/spans.hpp>
#include <array>

inline bool testSnesSpans() {
    using namespace citrogx;
    using namespace citrogx::snes;
    constexpr int w = 24, h = 16;
    constexpr QuadRect clip{0, 0, w, h};
    constexpr SpanPaint ink{0xEF908102, .375f, .625f, 2, -1.5f};
    std::array<QuadVertex, 4 * h> vertices{};
    std::array<bool, w * h> expected{};

    // Sample each band independently of the generator. Requiring exactly one hit
    // also catches repeated writes from intersecting squares in a thick line.
    auto check = [&](unsigned count) {
        for (unsigned i = 0; i < count; ++i) {
            const auto* v = vertices.data() + 4 * i;
            const float top = v[0].pos[1], bottom = v[2].pos[1];
            if (top != int(top) || bottom != int(bottom) || top >= bottom || top < 0 || bottom > h ||
                v[1].pos[1] != top || v[3].pos[1] != bottom) {
                return false;
            }
            for (unsigned j = 0; j < 4; ++j) {
                const auto& p = v[j];
                if (p.color != ink.color || p.pos[2] != ink.disparity || p.texcoord[0] != ink.u ||
                    p.texcoord[1] != ink.v || p.ptcoord[0] != p.pos[0] / 16 ||
                    p.ptcoord[1] != 128.f - p.pos[1] / 16 || p.pos[0] < 0 || p.pos[0] > w ||
                    p.pos[0] * 16 != int(p.pos[0] * 16)) {
                    return false;
                }
            }
        }
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                unsigned hits = 0;
                for (unsigned i = 0; i < count; ++i) {
                    const auto* v = vertices.data() + 4 * i;
                    const float a = v[2].pos[1] - (y + .5f), b = (y + .5f) - v[0].pos[1];
                    if (a <= 0 || b <= 0) {
                        continue;
                    }
                    const float left = a * v[0].pos[0] + b * v[2].pos[0];
                    const float right = a * v[1].pos[0] + b * v[3].pos[0];
                    const float center = (x + .5f) * (a + b);
                    if (left == center || right == center) {
                        return false;
                    }
                    hits += left < center && center < right;
                }
                if (hits != unsigned(expected[y * w + x])) {
                    return false;
                }
            }
        }
        return true;
    };

    // Force two adjacent faces to share a boundary. Center tests alone would
    // miss hairline gaps when an emulator samples at a higher resolution.
    const SpanRun upper{0, 8, 2 * 256, 9 * 256, 128, 128};
    const SpanRun lower{8, 16, 6 * 256, 13 * 256, 128, 128};
    auto all = std::span<QuadVertex>{vertices};
    const auto first = spanQuads(upper, clip), second = spanQuads(lower, clip);
    if (!first || !second || first + second > h ||
        !writeSpans(all.first(4 * first), upper, clip, ink) ||
        !writeSpans(all.subspan(4 * first, 4 * second), lower, clip, ink)) {
        return false;
    }
    if (vertices[4 * first - 2].pos[1] != 8 || vertices[4 * first].pos[1] != 8 ||
        vertices[4 * first - 2].ptcoord[1] != vertices[4 * first].ptcoord[1]) {
        return false;
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 2 + y / 2; x <= 9 + y / 2; ++x) {
            expected[y * w + x] = true;
        }
    }
    if (!check(first + second)) {
        return false;
    }
    if (writeSpans(all.first(4 * first - 1), upper, clip, ink) ||
        writeSpans(all, upper, clip, SpanPaint{0, 0, 0, 0}) ||
        writeLine(all, {0, 0, 1, 1}, {1024, 0, 1, 1}, ink)) {
        return false;
    }

    for (const auto run : {SpanRun{-4, 23, -900, 4095, 193, -27},
                           SpanRun{2, 15, 6090, 6640, -312, -157}, SpanRun{0, 16, 128, 255, 256, 256},
                           SpanRun{0, 16, -350, -1, 0, 0}, SpanRun{0, 16, 1792, 4618, 231, -145}}) {
        expected.fill(false);
        for (int y = std::max(0, int(run.top)); y < std::min(h, int(run.bottom)); ++y) {
            const int lo = run.left + (y - run.top) * run.leftStep;
            const int hi = run.right + (y - run.top) * run.rightStep;
            for (int x = 0; x < w; ++x) {
                expected[y * w + x] = lo < (x + 1) * 256 && hi >= x * 256;
            }
        }
        const auto count = spanQuads(run, clip);
        if (count > h || !writeSpans(all.first(count * 4), run, clip, ink) || !check(count)) {
            return false;
        }
    }

    // Independent integer point walk, retaining the initial endpoint at ties.
    for (int dx : {-16, -6, 0, 7, 18}) {
        for (int dy : {-10, -3, 0, 5, 8}) {
            for (int size = 1; size <= 4; ++size) {
                expected.fill(false);
                const int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
                const int steps = std::max(ax, ay);
                int x = 11, y = 7, error = steps / 2;
                for (int k = 0; k <= steps; ++k) {
                    for (int j = 0; j < size; ++j) {
                        for (int i = 0; i < size; ++i) {
                            const int col = x + i - (size - 1) / 2, row = y + j - (size - 1) / 2;
                            if (col >= 0 && col < w && row >= 0 && row < h) {
                                expected[row * w + col] = true;
                            }
                        }
                    }
                    error -= std::min(ax, ay);
                    if (ax >= ay || error < 0) {
                        x += dx < 0 ? -1 : 1;
                    }
                    if (ay > ax || error < 0) {
                        y += dy < 0 ? -1 : 1;
                    }
                    if (error < 0) {
                        error += steps;
                    }
                }
                const SpanLine line{11, 7, std::int16_t(11 + dx), std::int16_t(7 + dy),
                                    std::uint8_t(size)};
                const auto count = lineQuads(line, clip);
                if (count > h || !writeLine(all.first(count * 4), line, clip, ink) || !check(count)) {
                    return false;
                }
            }
        }
    }
    return true;
}
