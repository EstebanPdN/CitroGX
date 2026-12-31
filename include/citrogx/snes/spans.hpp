// Convert projected polygon edges and integer lines into ordered PICA200 quads.
#pragma once

#include "citrogx/quads.hpp"
#include <algorithm>
#include <cstdint>
#include <span>

namespace citrogx::snes {

// The source covers [top, bottom). At top the first and last included pixels
// are floor(left/256) and floor(right/256). Add the signed 8.8 steps per row.
struct SpanRun {
    std::int16_t top, bottom;
    std::int32_t left, right, leftStep, rightStep;
};

// Include both endpoints. Center a square brush at each point, with the extra
// pixel on the positive side of each axis when the brush width is even.
struct SpanLine {
    std::int16_t x0, y0, x1, y1;
    std::uint8_t thickness{1};
};

// For a solid draw only color and disparity matter. For dither, set u,v to
// the center of the other color in unit 0. Bind an 8x8 repeating checker to
// unit 1. Use the same cell size for adjacent runs to preserve the phase.
struct SpanPaint {
    std::uint32_t color;
    float u{}, v{};
    unsigned cell{1};
    float disparity{};
};

namespace span_detail {
struct Row {
    int left, right; // Half-open in integer pixels.
};

struct Band {
    int top, bottom;
    Row upper, lower; // X in sixteenths on the two row boundaries.
};

struct Output {
    std::span<QuadVertex> out;
    SpanPaint paint;
    unsigned count{};
    float unit{};

    void put(Band b) {
        ++count;
        if (out.size() < 4) {
            return;
        }
        auto vertex = [&](int x16, int y) -> QuadVertex {
            const float x = float(x16) / 16;
            return {{x, float(y), paint.disparity},
                    {paint.u, paint.v},
                    {x * unit, 128.f - float(y) * unit},
                    paint.color};
        };
        out[0] = vertex(b.upper.left, b.top);
        out[1] = vertex(b.upper.right, b.top);
        out[2] = vertex(b.lower.left, b.bottom);
        out[3] = vertex(b.lower.right, b.bottom);
        out = out.subspan(4);
    }
};

// Fit the first and last row centers, extending the side by half a row at
// each end. Integer Y boundaries meet even on supersampled render targets.
inline Band candidate(int top, int bottom, Row first, Row last) {
    const int steps = bottom - top - 1;
    auto extend = [steps](int a, int b) {
        if (!steps || a == b) {
            return 0;
        }
        const int n = (b - a) * 8;
        return (n + (n < 0 ? -steps : steps) / 2) / steps;
    };
    const int dl = extend(first.left, last.left), dr = extend(first.right, last.right);
    return {top,
            bottom,
            {first.left * 16 - dl, first.right * 16 - dr},
            {last.left * 16 + dl, last.right * 16 + dr}};
}

// Every pixel center must be strictly on its intended side. A center exactly
// on the edge would make coverage depend on rotation and triangle tie rules.
// Products fit signed 32 bits for a 1024-square raster.
template <class Sample> bool covers(Band b, Sample sample, int lo, int hi) {
    for (auto edge : {b.upper, b.lower}) {
        if (edge.left < lo * 16 || edge.right > hi * 16 || edge.left >= edge.right) {
            return false;
        }
    }
    const int rows = b.bottom - b.top;
    const int dx = b.lower.left - b.upper.left, dy = b.lower.right - b.upper.right;
    int l = b.upper.left * 2 * rows + dx;
    int r = b.upper.right * 2 * rows + dy;
    for (int y = b.top; y < b.bottom; ++y, l += 2 * dx, r += 2 * dy) {
        const Row wanted = sample(y);
        if (wanted.left >= wanted.right) {
            return false;
        }
        const int a = l - wanted.left * 32 * rows, c = r - wanted.right * 32 * rows;
        if (a <= -16 * rows || a >= 16 * rows || c <= -16 * rows || c >= 16 * rows) {
            return false;
        }
    }
    return true;
}

// At most eleven nested calls. Each leaf is either empty or one exact quad.
template <class Sample>
void partition(Output& output, int top, int bottom, int lo, int hi, Sample sample) {
    while (top < bottom) {
        const Row row = sample(top);
        if (row.left < row.right) {
            break;
        }
        ++top;
    }
    while (top < bottom) {
        const Row row = sample(bottom - 1);
        if (row.left < row.right) {
            break;
        }
        --bottom;
    }
    if (top == bottom) {
        return;
    }
    const Band band = candidate(top, bottom, sample(top), sample(bottom - 1));
    if (bottom - top == 1 || covers(band, sample, lo, hi)) {
        output.put(band);
        return;
    }
    const int mid = (top + bottom) / 2;
    partition(output, top, mid, lo, hi, sample);
    partition(output, mid, bottom, lo, hi, sample);
}

inline bool valid(QuadRect c) {
    return c.width <= 1024 && c.x <= 1024 - c.width && c.height <= 1024 && c.y <= 1024 - c.height;
}

inline void convert(Output& out, SpanRun run, QuadRect clip) {
    const int lo = int(clip.x), hi = int(clip.x + clip.width);
    const int start = std::max(int(run.top), int(clip.y));
    const int end = std::min(int(run.bottom), int(clip.y + clip.height));
    if (start >= end) {
        return;
    }
    partition(out, start, end, lo, hi, [&](int y) {
        const std::int64_t i = y - int(run.top);
        // Signed right shift rounds negative values toward minus infinity in C++20.
        const auto l = (run.left + i * run.leftStep) >> 8;
        const auto r = (run.right + i * run.rightStep) >> 8;
        return Row{int(std::clamp<std::int64_t>(l, lo, hi)),
                   int(std::clamp<std::int64_t>(r + 1, lo, hi))};
    });
}

// Invert the strict-underflow Bresenham step to find the interval of brush
// centers contributing to each scanline. A thick line writes every pixel
// only once, even with source-over blending.
inline void convert(Output& out, SpanLine line, QuadRect clip) {
    if (!line.thickness) {
        return;
    }
    const int lo = int(clip.x), hi = int(clip.x + clip.width);
    const int before = (line.thickness - 1) / 2, after = line.thickness - 1 - before;
    const int ymin = std::min(line.y0, line.y1), ymax = std::max(line.y0, line.y1);
    const int start = std::max(ymin - before, int(clip.y));
    const int end = std::min(ymax + after + 1, int(clip.y + clip.height));
    if (start >= end) {
        return;
    }
    const unsigned dx = unsigned(std::max(line.x0, line.x1) - std::min(line.x0, line.x1));
    const unsigned dy = unsigned(ymax - ymin);
    const int step = line.x1 < line.x0 ? -1 : 1;
    partition(out, start, end, lo, hi, [&](int y) {
        const int bottom = std::min(y + before, ymax), top = std::max(y - after, ymin);
        const unsigned a = unsigned(line.y1 < line.y0 ? ymax - bottom : top - ymin);
        const unsigned b = unsigned(line.y1 < line.y0 ? ymax - top : bottom - ymin);
        unsigned first = 0, last = dx;
        if (dy && dx <= dy) {
            first = (a * dx + (dy - 1) / 2) / dy;
            last = (b * dx + (dy - 1) / 2) / dy;
        } else if (dy) {
            auto begin = [&](unsigned k) { return (k * dx - (dx - 1) / 2 + dy - 1) / dy; };
            if (a) {
                first = begin(a);
            }
            if (b < dy) {
                last = begin(b + 1) - 1;
            }
        }
        const int p = line.x0 + step * int(first), q = line.x0 + step * int(last);
        return Row{std::max(lo, std::min(p, q) - before), std::min(hi, std::max(p, q) + after + 1)};
    });
}

template <class T> unsigned count(T source, QuadRect clip) {
    if (!valid(clip)) {
        return 0;
    }
    Output out{};
    convert(out, source, clip);
    return out.count;
}

template <class T>
bool write(std::span<QuadVertex> vertices, T source, QuadRect clip, SpanPaint paint) {
    if (!valid(clip) || !paint.cell) {
        return false;
    }
    Output out{vertices, paint, 0, 0.125f / float(paint.cell)};
    convert(out, source, clip);
    return out.count <= vertices.size() / 4;
}
} // namespace span_detail

// Clip in top-left source coordinates within [0,1024) on each axis. Reserve
// exactly this many quads, or skip an empty result. Invalid clips count as zero.
inline unsigned spanQuads(SpanRun run, QuadRect clip) {
    return span_detail::count(run, clip);
}
inline unsigned lineQuads(SpanLine line, QuadRect clip) {
    return span_detail::count(line, clip);
}

// Write into the reserved vertex span. On a short buffer a prefix can be
// written. Discard it on failure. The center check assumes a 1:1 projection.
// Use QuadList::nearest to enlarge a completed image at fractional scales.
inline bool writeSpans(std::span<QuadVertex> out, SpanRun run, QuadRect clip, SpanPaint paint) {
    return span_detail::write(out, run, clip, paint);
}
inline bool writeLine(std::span<QuadVertex> out, SpanLine line, QuadRect clip, SpanPaint paint) {
    return span_detail::write(out, line, clip, paint);
}
} // namespace citrogx::snes
